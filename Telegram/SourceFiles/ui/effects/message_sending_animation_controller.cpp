/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/effects/message_sending_animation_controller.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/view/media/history_view_media.h"
#include "history/view/history_view_element.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "media/audio/media_audio_track.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/effects/animation_value.h"
#include "ui/effects/animation_value_f.h"
#include "ui/effects/animations.h"
#include "ui/effects/message_sending_text_flight.h"
#include "ui/text/text_isolated_emoji.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/rect.h"
#include "ui/rp_widget.h"
#include "window/window_session_controller.h"

#include "styles/style_chat.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_chat_style.h"

// AyuGram includes
#include "ayu/ui/fluida.h"


namespace Ui {
namespace {

constexpr auto kSurroundingProgress = 0.5;
constexpr auto kVoiceDuration = crl::time(610);
constexpr auto kVoiceSlide = crl::time(480);
constexpr auto kVideoDuration = crl::time(650);
constexpr auto kRecordingSnapshotLifetime = crl::time(1000);

[[nodiscard]] bool IsLocalSend(not_null<HistoryItem*> item) {
	return Ayu::Fluida::Enabled()
		&& item->isLocal()
		&& item->isSending()
		&& !item->isScheduled()
		&& (item->out() || item->history()->peer->isSelf());
}

[[nodiscard]] bool IsSendingRecording(not_null<HistoryItem*> item) {
	if (!IsLocalSend(item) || !item->emptyText()) {
		return false;
	}
	const auto media = item->media();
	const auto document = media ? media->document() : nullptr;
	return document
		&& document->uploading()
		&& (document->isVideoMessage() || document->isVoiceMessage());
}

[[nodiscard]] float64 RecordingRise(bool video, float64 progress) {
	return video
		? MessageSendingReveal::Slide(progress)
		: MessageSendingReveal::Rise(progress);
}

[[nodiscard]] base::unique_qptr<RpWidget> ShowRecordingFlight(
		not_null<RpWidget*> parent,
		MessageSendingAnimationController::SendingTarget &&target,
		const RecordingSnapshot &snapshot,
		Fn<void()> done) {
	const auto view = target.view();
	const auto top = target.globalTopLeft(true);
	if (!view || !top || !view->media() || snapshot.frame.isNull()) {
		return nullptr;
	}
	const auto video = view->data()->media()->document()->isVideoMessage();
	const auto start = parent->mapFromGlobal(*top);
	auto context = target.paintContext();
	const auto area = QRect(
		start.x(),
		context.area.y() - context.viewport.y(),
		context.area.width(),
		context.area.height());
	const auto clip = area.adjusted(0, 0, 0, st::historySendSize.height());
	const auto from = parent->mapFromGlobal(snapshot.globalGeometry);
	if (from.isEmpty() || !clip.contains(rect::center(from))) {
		return nullptr;
	}
	auto bounds = view->innerGeometry().marginsAdded(st::msgPadding)
		.intersected(Rect(QSize(view->width(), view->height())));
	bounds.setTop(std::min(view->marginTop(), bounds.top()));
	if (bounds.isEmpty() || bounds.height() > area.height()
		|| bounds.width() > area.width()) {
		return nullptr;
	}

	const auto ratio = style::DevicePixelRatio();
	auto frame = QImage(
		bounds.size() * ratio,
		QImage::Format_ARGB32_Premultiplied);
	frame.setDevicePixelRatio(ratio);
	frame.fill(Qt::transparent);
	{
		auto p = Painter(&frame);
		p.translate(-bounds.topLeft());
		context.translate(0, -start.y() - context.viewport.y());
		context.clip = bounds;
		context.outbg = view->hasOutLayout();
		view->draw(p, context);
	}

	auto result = base::make_unique_q<RpWidget>(parent);
	const auto raw = result.get();
	raw->setAttribute(Qt::WA_TransparentForMouseEvents);
	struct State {
		Animations::Simple animation;
		QPoint position;
		QRect message;
		QRect preview;
		float64 mix = 0.;
	};
	const auto state = raw->lifetime().make_state<State>();
	state->position = start;
	rpl::merge(
		std::move(target.changes),
		std::move(target.revealChanges)
	) | rpl::on_next([=, locate = std::move(target.globalTopLeft)] {
		if (const auto point = locate(true)) {
			state->position = parent->mapFromGlobal(*point);
		} else {
			raw->hide();
		}
	}, raw->lifetime());

	const auto media = video
		? view->media()->contentRectForReactions().translated(
			view->mediaTopLeft()).intersected(bounds)
		: QRect();
	const auto focus = media.isEmpty() ? bounds : media;
	const auto source = rect::center(from);
	const auto offset = rect::center(focus) - bounds.topLeft();
	const auto inset = st::radialLine;
	const auto arc = st::historySendSize.height() * (video ? 1.1 : .42);
	raw->paintRequest() | rpl::on_next([=, image = snapshot.frame] {
		auto p = QPainter(raw);
		auto hq = PainterHighQualityEnabler(p);
		p.translate(-raw->pos());
		p.setClipRect(clip);
		const auto box = state->preview;
		const auto mix = state->mix;
		if (video) {
			if (mix < 1.) {
				p.setOpacity(1. - mix);
				p.setPen(QPen(st::activeButtonBg->c, inset));
				p.drawEllipse(box);
				p.setOpacity(1.);
				p.drawImage(box, image);
			}
			p.setOpacity(mix);
		} else if (mix < 1.) {
			const auto full = state->message.united(box);
			const auto split = anim::interpolate(0, full.width(), mix);
			const auto part = [&](int x, int w) {
				return style::rtlrect(x, 0, w, full.height(), full.width())
					.translated(full.topLeft())
					.intersected(clip);
			};
			p.setClipRect(part(split, full.width() - split));
			const auto radius = box.height() / 2.;
			p.setPen(Qt::NoPen);
			p.setBrush(st::historyComposeAreaBg);
			p.drawRoundedRect(box, radius, radius);
			const auto padding = anim::interpolate(0, st::msgPadding.left(), mix);
			p.drawImage(QRect(
				box.x() + padding,
				rect::center(box).y() - from.height() / 2,
				box.width() - 2 * padding,
				from.height()), image);
			p.setClipRect(part(0, split));
		}
		if (mix > 0.) {
			p.drawImage(state->message, frame);
		}
	}, raw->lifetime());

	const auto move = [=, lookup = std::move(target.view)](float64 progress) {
		if (!lookup()) {
			raw->hide();
			return;
		}
		auto destination = bounds.translated(state->position);
		if (destination.bottom() > area.bottom()) {
			destination.moveBottom(area.bottom());
		}
		const auto end = destination.topLeft() + offset;
		const auto rise = RecordingRise(video, progress);
		const auto slide = video
			? rise
			: MessageSendingReveal::Slide(
				std::min(1., progress * kVoiceDuration / kVoiceSlide));
		const auto bend = std::sin(M_PI * slide);
		const auto dx = video ? (end.x() - source.x()) / 10 : 0;
		const auto center = QPoint(
			anim::interpolate(source.x(), end.x(), slide) + qRound(dx * bend),
			anim::interpolate(source.y(), end.y(), rise) - qRound(arc * bend));
		const auto width = anim::interpolate(from.width(), focus.width(), slide);
		const auto height = video
			? width
			: anim::interpolate(
				std::max(from.height(), st::historyAttach.rippleAreaSize),
				focus.height(),
				rise);
		const auto size = QSize(width, height);
		state->preview = QRect(center - rect::center(Rect(size)), size);
		const auto scale = video ? width / double(focus.width()) : 1.;
		state->message = QRect(center - offset * scale, bounds.size() * scale);
		state->mix = video
			? std::clamp((progress - .68) / .3, 0., 1.)
			: MessageSendingReveal::Slide(
				std::clamp((progress - .29) / .48, 0., 1.));
		raw->setGeometry(state->message.united(state->preview)
			.marginsAdded({ inset, inset, inset, inset }));
		raw->update();
	};
	move(0.);
	raw->show();
	raw->raise();
	state->animation.start(
		move,
		0.,
		1.,
		video ? kVideoDuration : kVoiceDuration);
	state->animation.setFinishedCallback(std::move(done));
	return result;
}

inline float64 OffsetMid(int value, float64 min, float64 max = 1.) {
	return ((value * max) - (value * min)) / 2.;
}

class Content final : public RpWidget {
public:
	Content(
		not_null<RpWidget*> parent,
		not_null<Window::SessionController*> controller,
		MessageSendingAnimationFrom &&fromInfo,
		MessageSendingAnimationController::SendingInfoTo &&to);

	[[nodiscard]] rpl::producer<> destroyRequests() const;

protected:
	void paintEvent(QPaintEvent *e) override;

private:
 	using Context = Ui::ChatPaintContext;

	void createSurrounding();
	void createBubble();
	HistoryView::Element *maybeView() const;
	bool checkView(HistoryView::Element *currentView) const;
	void drawContent(Painter &p, float64 progress) const;

	const not_null<Window::SessionController*> _controller;
	const bool _crop;
	const bool _isText;
	MessageSendingAnimationController::SendingInfoTo _toInfo;
	QRect _from;
	QPoint _to;
	QRect _innerContentRect;

	Animations::Simple _animation;
	float64 _minScale = 0;

	struct {
		base::unique_qptr<Ui::RpWidget> widget;
		QPoint offsetFromContent;
	} _bubble;
	base::unique_qptr<Ui::RpWidget> _surrounding;

	rpl::event_stream<> _destroyRequests;

};

Content::Content(
	not_null<RpWidget*> parent,
	not_null<Window::SessionController*> controller,
	MessageSendingAnimationFrom &&fromInfo,
	MessageSendingAnimationController::SendingInfoTo &&to)
: RpWidget(parent)
, _controller(controller)
, _crop(fromInfo.crop)
, _isText(fromInfo.type == MessageSendingAnimationFrom::Type::Text)
, _toInfo(std::move(to))
, _from(parent->mapFromGlobal(fromInfo.globalStartGeometry))
, _innerContentRect(_isText
	? [&] {
		const auto g = maybeView()->innerGeometry();
		return Rect(g.size()) + QMargins(0, g.top(), 0, 0);
	}()
	: maybeView()->media()->contentRectForReactions())
, _minScale(!_isText
	? float64(_from.height()) / _innerContentRect.height()
	: 1.) {
	Expects(_toInfo.view != nullptr);
	Expects(_toInfo.paintContext != nullptr);

	show();
	setAttribute(Qt::WA_TransparentForMouseEvents);
	raise();

	base::take(
		_toInfo.globalEndTopLeft
	) | rpl::distinct_until_changed(
	) | rpl::on_next([=](const std::optional<QPoint> &p) {
		if (p) {
			_to = parent->mapFromGlobal(*p);
		} else {
			_destroyRequests.fire({});
		}
	}, lifetime());

	_controller->session().downloaderTaskFinished(
	) | rpl::on_next([=] {
		update();
	}, lifetime());

	resize(_innerContentRect.size());

	const auto innerGeometry = maybeView()->innerGeometry();

	auto animationCallback = [=](float64 value) {
		auto resultFrom = rect();
		if (_isText) {
			resultFrom.moveTo(
				style::RightToLeft()
					? (rect::right(_from) - resultFrom.width())
					: _from.left(),
				_from.y());
			// Calculating relative values for all possible cases
			// is too complex, so we manually set the position
			// for the simplest case.
			resultFrom.translate(st::messageSendingAnimationTextFromOffset);
		} else {
			resultFrom.moveCenter(_from.center());
		}

		const auto resultTo = _isText
			? _to + innerGeometry.topLeft()
			: _to + innerGeometry.topLeft() + _innerContentRect.topLeft();
		const auto xEase = anim::easeOutQuint(1.0, value);
		const auto x = anim::interpolate(resultFrom.x(), resultTo.x(), xEase);
		const auto y = anim::interpolate(resultFrom.y(), resultTo.y(), value);
		if (!_isText) {
			// Text-only messages are drawing only in _bubble.widget.
			moveToLeft(x, y);
			update();
		} else {
			setUpdatesEnabled(false);
		}

		if ((value > kSurroundingProgress || _isText)
			&& !_surrounding
			&& !_bubble.widget) {
			const auto currentView = maybeView();
			if (!checkView(currentView)) {
				return;
			}
			if (_isText || currentView->hasBubble()) {
				createBubble();
			} else {
				createSurrounding();
			}
		}
		if (_surrounding) {
			_surrounding->moveToLeft(
				x - _innerContentRect.x(),
				y - _innerContentRect.y());
		}
		if (_bubble.widget) {
			_bubble.widget->moveToLeft(
				x - _bubble.offsetFromContent.x(),
				y - _bubble.offsetFromContent.y());
		}

		if (value == 1.) {
			const auto currentView = maybeView();
			if (!checkView(currentView)) {
				return;
			}
			const auto controller = _controller;
			_destroyRequests.fire({});
			controller->session().data().requestViewRepaint(currentView);
		}
	};
	animationCallback(0.);
	_animation.start(
		std::move(animationCallback),
		0.,
		1.,
		st::itemRevealDuration,
		anim::easeOutQuint);
}

HistoryView::Element *Content::maybeView() const {
	return _toInfo.view();
}

bool Content::checkView(HistoryView::Element *currentView) const {
	if (!currentView) {
		_destroyRequests.fire({});
		return false;
	}
	return true;
}

void Content::paintEvent(QPaintEvent *e) {
	const auto progress = _animation.value(_animation.animating() ? 0. : 1.);

	if (!_crop) {
		Painter p(this);
		p.fillRect(e->rect(), Qt::transparent);
		drawContent(p, progress);
	} else {
		// Use QImage to make CompositionMode_Clear work.
		auto image = QImage(
			size() * style::DevicePixelRatio(),
			QImage::Format_ARGB32_Premultiplied);
		image.setDevicePixelRatio(style::DevicePixelRatio());
		image.fill(Qt::transparent);

		const auto scaledFromSize = _from.size().scaled(
			_innerContentRect.size(),
			Qt::KeepAspectRatio);
		const auto cropW = std::ceil(
			(_innerContentRect.width() - scaledFromSize.width())
				/ 2.
				* (1. - std::clamp(progress / kSurroundingProgress, 0., 1.)));

		{
			Painter p(&image);
			drawContent(p, progress);
			p.setCompositionMode(QPainter::CompositionMode_Clear);
			p.fillRect(
				QRect(0, 0, cropW, _innerContentRect.height()),
				Qt::black);
			p.fillRect(
				QRect(
					_innerContentRect.width() - cropW,
					0,
					cropW,
					_innerContentRect.height()),
				Qt::black);
		}

		auto p = QPainter(this);
		p.drawImage(QPoint(), std::move(image));
	}
}

void Content::drawContent(Painter &p, float64 progress) const {
	const auto scale = anim::interpolateF(_minScale, 1., progress);

	p.translate(
		(1 - progress) * OffsetMid(width(), _minScale),
		(1 - progress) * OffsetMid(height(), _minScale));
	p.scale(scale, scale);

	const auto currentView = maybeView();
	if (!checkView(currentView)) {
		return;
	}

	auto context = _toInfo.paintContext();
	context.skipDrawingParts = Context::SkipDrawingParts::Surrounding;
	context.outbg = currentView->hasOutLayout();
	p.translate(-_innerContentRect.topLeft());
	currentView->media()->draw(p, context);
}

rpl::producer<> Content::destroyRequests() const {
	return _destroyRequests.events();
}

void Content::createSurrounding() {
	_surrounding = base::make_unique_q<Ui::RpWidget>(parentWidget());
	_surrounding->setAttribute(Qt::WA_TransparentForMouseEvents);

	const auto currentView = maybeView();
	if (!checkView(currentView)) {
		return;
	}
	const auto surroundingSize = currentView->innerGeometry().size();
	const auto offset = _innerContentRect.topLeft();

	_surrounding->resize(surroundingSize);
	_surrounding->show();

	// Do not raise.
	_surrounding->stackUnder(this);
	stackUnder(_surrounding.get());

	_surrounding->paintRequest(
	) | rpl::on_next([=, size = surroundingSize](const QRect &r) {
		Painter p(_surrounding);

		p.fillRect(r, Qt::transparent);

		const auto progress = _animation.value(0.);
		const auto revProgress = 1. - progress;

		const auto divider = 1. - kSurroundingProgress;
		const auto alpha = (divider - revProgress) / divider;
		p.setOpacity(alpha);

		const auto scale = anim::interpolateF(_minScale, 1., progress);

		p.translate(
			revProgress * OffsetMid(size.width() + offset.x(), _minScale),
			revProgress * OffsetMid(size.height() + offset.y(), _minScale));
		p.scale(scale, scale);

		const auto currentView = maybeView();
		if (!checkView(currentView)) {
			return;
		}

		auto context = _toInfo.paintContext();
		context.skipDrawingParts = Context::SkipDrawingParts::Content;
		context.outbg = currentView->hasOutLayout();

		currentView->media()->draw(p, context);
	}, _surrounding->lifetime());
}

void Content::createBubble() {
	_bubble.widget = base::make_unique_q<Ui::RpWidget>(parentWidget());
	_bubble.widget->setAttribute(Qt::WA_TransparentForMouseEvents);

	const auto currentView = maybeView();
	if (!checkView(currentView)) {
		return;
	}
	const auto innerGeometry = currentView->innerGeometry();

	const auto tailWidth = st::historyBubbleTailOutLeft.width();
	_bubble.offsetFromContent = QPoint(
		(currentView->hasOutLayout()
			&& (currentView->delegate()->elementChatMode()
				!= HistoryView::ElementChatMode::Wide))
			? 0
			: tailWidth,
		innerGeometry.y());

	const auto scaleOffset = QPoint(0, innerGeometry.y());
	const auto paintOffsetLeft = innerGeometry.x()
		- _bubble.offsetFromContent.x();

	const auto hasCommentsButton = currentView->data()->repliesAreComments()
		|| currentView->data()->externalReply();
	_bubble.widget->resize(innerGeometry.size()
		+ QSize(
			(currentView->hasOutLayout() ? tailWidth : 0)
				+ (_isText && currentView->data()->isPost()
					? rect::m::sum::h(st::msgPadding)
						+ st::historyFastShareSize
					: 0),
			(hasCommentsButton || _isText) ? innerGeometry.y() : 0));
	_bubble.widget->show();

	_bubble.widget->stackUnder(this);

	_bubble.widget->paintRequest(
	) | rpl::on_next([=, raw = _bubble.widget.get()](const QRect &r) {
		auto p = Painter(raw);

		p.fillRect(r, Qt::transparent);

		const auto progress = _animation.value(0.);
		const auto revProgress = 1. - progress;

		const auto divider = 1. - (_isText ? 0. : kSurroundingProgress);
		const auto alpha = (divider - revProgress) / divider;
		p.setOpacity(alpha);

	 	const auto scale = anim::interpolateF(_minScale, 1., progress);

	 	p.translate(
	 		revProgress * OffsetMid(width() + scaleOffset.x(), _minScale),
	 		revProgress * OffsetMid(height() + scaleOffset.y(), _minScale));
	 	p.scale(scale, scale);

		const auto currentView = maybeView();
		if (!checkView(currentView)) {
			return;
		}

		auto context = _toInfo.paintContext();
		context.skipDrawingParts = Context::SkipDrawingParts::Content;
		context.outbg = currentView->hasOutLayout();

		const auto diff = context.viewport.height() - raw->height();
		auto bottom = anim::interpolate(_from.y(), _to.y(), progress);
		if (bottom > diff) {
			bottom = diff;
		}
		if (bottom < raw->height()) {
			bottom = raw->height();
		}
		context.translate(paintOffsetLeft, -context.viewport.y() - bottom);
		p.translate(-paintOffsetLeft, 0);

		currentView->draw(p, context);
		if (_isText) {
			p.setOpacity(1.);
			p.setClipRect(QRect(0, 0, 0, 0));
			context.skipDrawingParts = Context::SkipDrawingParts::Bubble;
			currentView->draw(p, context);
		}
	}, _bubble.widget->lifetime());
}

[[nodiscard]] MessageSendingAnimationController::SendingInfoTo TrackTarget(
		MessageSendingAnimationController::SendingTarget &&target) {
	const auto globalTopLeft = std::move(target.globalTopLeft);
	auto globalEndTopLeft = rpl::duplicate(
		target.changes
	) | rpl::map([=] {
		return globalTopLeft(false);
	});
	auto globalLiveTopLeft = rpl::merge(
		std::move(target.changes),
		std::move(target.revealChanges)
	) | rpl::map([=] {
		return globalTopLeft(true);
	});
	return {
		.globalEndTopLeft = std::move(globalEndTopLeft),
		.globalLiveTopLeft = std::move(globalLiveTopLeft),
		.view = std::move(target.view),
		.paintContext = std::move(target.paintContext),
	};
}

} // namespace

float64 MessageSendingReveal::Slide(float64 progress) {
	const auto t = progress;
	return t * t * t * (10. + t * (6. * t - 15.));
}

float64 MessageSendingReveal::Rise(float64 progress) {
	const auto t = 1. - progress;
	return 1. - t * t * t * t * (1. + 4. * progress);
}

MessageSendingAnimationController::MessageSendingAnimationController(
	not_null<Window::SessionController*> controller)
: _controller(controller)
, _expireRecording([=] { _recording.reset(); }) {
	subscribeToDestructions();

	_controller->session().data().newItemAdded(
	) | rpl::on_next([=](not_null<HistoryItem*> item) {
		const auto i = _itemSendPending.find(item->id);
		if ((i != end(_itemSendPending)) && i->second.from.fieldText) {
			i->second.snapshot = ShowSendingFieldText(
				_controller->content(),
				*i->second.from.fieldText);
		}
	}, _lifetime);
}

MessageSendingAnimationController::~MessageSendingAnimationController()
	= default;

void MessageSendingAnimationController::playSentSound(
		not_null<HistoryItem*> item) {
	auto &settings = Core::App().settings();
	if (!IsLocalSend(item)
		|| item->isSilent()
		|| !settings.soundNotify()
		|| !settings.notificationsVolume()
		|| !settings.readPref<bool>("fluida-send-sound"_cs, false)
		|| !_controller->content()->window()->isActiveWindow()) {
		return;
	}
	if (!_sentSound) {
		_sentSound = Media::Audio::Current().createTrack();
		_sentSound->fillFromFile(u":/fluida/sent.mp3"_q);
	}
	_sentSound->playOnce();
}

void MessageSendingAnimationController::subscribeToDestructions() {
	_controller->session().data().itemIdChanged(
	) | rpl::on_next([=](Data::Session::IdChange change) {
		_itemSendPending.remove(change.oldId);
	}, _lifetime);

	_controller->session().data().itemRemoved(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		_itemSendPending.remove(item->id);
		_processing.remove(item);
	}, _lifetime);
}

void MessageSendingAnimationController::appendSending(
		MessageSendingAnimationFrom from) {
	if (anim::Disabled()) {
		return;
	}
	if (from.localId) {
		_itemSendPending[*from.localId].from = std::move(from);
	}
}

void MessageSendingAnimationController::appendRecording(
		PeerId peer,
		int64 bytes,
		bool video,
		const RecordingSnapshot &snapshot) {
	const auto left = snapshot.capturedAt
		+ kRecordingSnapshotLifetime
		- crl::now();
	_recording.reset();
	if (snapshot.frame.isNull()
		|| left <= 0
		|| !Ayu::Fluida::Enabled()
		|| anim::Disabled()
		|| PowerSaving::On(PowerSaving::kAnimations)
		|| PowerSaving::On(PowerSaving::kChatEffects)) {
		return;
	}
	auto preview = ShowSendingPreview(
		_controller->content(),
		snapshot.globalGeometry,
		snapshot.frame);
	_controller->activeChatChanges() | rpl::on_next([=] {
		_recording.reset();
	}, preview->lifetime());
	_recording = PendingRecording{
		peer,
		bytes,
		video,
		snapshot,
		std::move(preview),
	};
	_expireRecording.callOnce(left);
}

auto MessageSendingAnimationController::startAnimation(
		SendingTarget &&target,
		bool textFlightOnly)
-> std::optional<MessageSendingReveal> {
	const auto view = target.view();
	if (!view) {
		return std::nullopt;
	}
	const auto item = view->data();
	if (anim::Disabled()
		|| (Ayu::Fluida::Enabled() && PowerSaving::On(PowerSaving::kAnimations))
		|| PowerSaving::On(PowerSaving::Flag::kChatEffects)) {
		dropPendingSnapshot(item);
		_recording.reset();
		return std::nullopt;
	}
	const auto container = _controller->content();

	const auto it = _itemSendPending.find(item->fullId().msg);
	if (it == end(_itemSendPending)) {
		if (!textFlightOnly
			&& IsSendingRecording(item)
			&& !_processing.contains(item)) {
			const auto document = item->media()->document();
			const auto video = document->isVideoMessage();
			if (!_recording
				|| _recording->peer != item->history()->peer->id
				|| _recording->video != video
				|| _recording->bytes != document->size
				|| crl::now() - _recording->snapshot.capturedAt
					>= kRecordingSnapshotLifetime) {
				return std::nullopt;
			}
			auto snapshot = std::move(_recording->snapshot);
			_recording.reset();
			_expireRecording.cancel();
			const auto done = [=] {
				_processing.erase(item);
				_controller->session().data().requestItemRepaint(item);
			};
			auto flight = ShowRecordingFlight(
				container,
				std::move(target),
				snapshot,
				done);
			if (flight) {
				_processing.emplace(item, std::move(flight));
				playSentSound(item);
				return MessageSendingReveal{
					.duration = video ? kVideoDuration : kVoiceDuration,
					.height = [=](int height, int lift, float64 progress) {
						return anim::interpolate(
							height - lift,
							0,
							RecordingRise(video, progress));
					},
				};
			}
		}
		return std::nullopt;
	}
	auto to = TrackTarget(std::move(target));
	// The snapshot lives until return, so the text never blinks out.
	auto [from, snapshot] = std::move(it->second);
	_itemSendPending.erase(it);

	if (view->isolatedEmoji() || view->onlyCustomEmoji()) {
		return std::nullopt;
	}

	auto prepared = from.fieldText
		? MessageSendingTextFlight::Prepare(*from.fieldText, to)
		: MessageSendingTextFlight::Preparation(v::null);
	const auto ready = std::get_if<MessageSendingTextFlight::Prepared>(
		&prepared);
	if (ready) {
		auto flight = base::make_unique_q<MessageSendingTextFlight>(
			container,
			std::move(*ready),
			std::move(to));

		flight->destroyRequests(
		) | rpl::on_next([=] {
			_processing.erase(item);
		}, flight->lifetime());

		auto reveal = flight->reveal();
		_processing.emplace(item, std::move(flight));
		playSentSound(item);
		return reveal;
	} else if (textFlightOnly
		|| v::is<MessageSendingTextFlight::Refused>(prepared)) {
		return std::nullopt;
	}

	auto content = base::make_unique_q<Content>(
		container,
		_controller,
		std::move(from),
		std::move(to));

	content->destroyRequests(
	) | rpl::on_next([=] {
		_processing.erase(item);
	}, content->lifetime());

	_processing.emplace(item, std::move(content));
	playSentSound(item);
	return std::nullopt;
}

bool MessageSendingAnimationController::hasAnimatedMessage(
		not_null<HistoryItem*> item) const {
	return _processing.contains(item);
}

void MessageSendingAnimationController::startPendingTextFlights(
		const std::vector<not_null<HistoryView::Element*>> &views,
		Fn<void(not_null<HistoryItem*>)> start) {
	for (const auto &view : views) {
		const auto item = view->data();
		const auto i = _itemSendPending.find(item->id);
		if ((i != end(_itemSendPending)) && i->second.from.fieldText) {
			start(item);
		}
	}
}

void MessageSendingAnimationController::dropPendingSnapshot(
		not_null<HistoryItem*> item) {
	const auto i = _itemSendPending.find(item->id);
	if (i != end(_itemSendPending)) {
		i->second.from.fieldText = std::nullopt;
		i->second.snapshot = nullptr;
	}
}

void MessageSendingAnimationController::clear() {
	_expireRecording.cancel();
	_recording.reset();
	_itemSendPending.clear();
	_processing.clear();
}

bool MessageSendingAnimationController::checkExpectedType(
		not_null<HistoryItem*> item) {
	const auto it = _itemSendPending.find(item->id);
	if (it == end(_itemSendPending)) {
		return IsSendingRecording(item);
	}
	const auto type = it->second.from.type;
	const auto isSticker = type == MessageSendingAnimationFrom::Type::Sticker;
	const auto isGif = type == MessageSendingAnimationFrom::Type::Gif;
	const auto isText = type == MessageSendingAnimationFrom::Type::Text;
	if (isSticker || isGif) {
		if (item->emptyText()) {
			if (const auto media = item->media()) {
				if (const auto document = media->document()) {
					if ((isGif && document->isGifv())
						|| (isSticker && document->sticker())) {
						return true;
					}
				}
			}
		}
	} else if (isText && !item->media()) {
		return true;
	}
	_itemSendPending.erase(it);
	return false;
}

} // namespace Ui
