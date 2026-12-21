#include "ayu/ui/fluida_profile.h"

#include "api/api_peer_photo.h"
#include "apiwrap.h"
#include "ayu/ayu_settings.h"
#include "ayu/ui/fluida.h"
#include "chat_helpers/compose/compose_show.h"
#include "data/data_changes.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_photo_media.h"
#include "data/data_saved_music.h"
#include "data/data_session.h"
#include "data/data_stories.h"
#include "data/data_user.h"
#include "history/history_item.h"
#include "info/info_memento.h"
#include "info/peer_gifts/info_peer_gifts_widget.h"
#include "info/profile/info_profile_badge.h"
#include "info/profile/info_profile_emoji_status_panel.h"
#include "info/profile/info_profile_values.h"
#include "info/saved/info_saved_music_widget.h"
#include "info/stories/info_stories_widget.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_instance.h"
#include "media/stories/media_stories_post.h"
#include "rpl/variable.h"
#include "settings/sections/settings_information.h"
#include "ui/abstract_button.h"
#include "ui/boxes/peer_qr_box.h"
#include "ui/controls/userpic_button.h"
#include "ui/effects/animations.h"
#include "ui/image/image.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/text/format_song_document_name.h"
#include "ui/text/text_utilities.h"
#include "ui/ui_utility.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/widgets/scroll_area.h"
#include "window/window_session_controller.h"

#include "styles/style_fluida_profile.h"
#include "styles/style_info.h"
#include "styles/style_menu_icons.h"
#include "styles/style_userpic_button.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtWidgets/QGraphicsOpacityEffect>

namespace Ayu::Fluida {
namespace {

namespace Ui = ::Ui;
using Button = Ui::AbstractButton;
using Controller = ::Window::SessionController;
using Paint = Fn<void(Painter&, QRect, bool)>;

constexpr auto kPreviewCount = 3;
constexpr auto kArchiveTab = 1;
constexpr auto kGiftsTab = 2;
constexpr auto kRevealDuration = crl::time(420);
constexpr auto kLoginLead = crl::time(330);
constexpr auto kTabDuration = crl::time(235);
constexpr auto kWaveFollow = crl::time(68);
constexpr auto kWaveFade = crl::time(520);
constexpr auto kWaveColumns = 32;
constexpr auto kWaveRows = 8;
constexpr auto kStoryHover = crl::time(210);

[[nodiscard]] QColor ProfileBackground() {
	const auto bg = st::windowBg->c;
	return (bg.lightness() < st::windowFg->c.lightness()) ? bg.darker(123) : bg;
}

[[nodiscard]] bool MotionEnabled() {
	return !anim::Disabled() && !PowerSaving::On(PowerSaving::kAnimations);
}

[[nodiscard]] float64 Phase(float64 t, float64 start, float64 end) {
	return anim::easeOutCubic(1., std::clamp((t - start) / (end - start), 0., 1.));
}

void Fade(QWidget *widget, float64 opacity) {
	if (!widget) {
		return;
	}
	auto effect = qobject_cast<QGraphicsOpacityEffect*>(widget->graphicsEffect());
	if (opacity >= 1.) {
		if (effect) {
			widget->setGraphicsEffect(nullptr);
		}
		return;
	}
	if (!effect) {
		effect = Ui::CreateChild<QGraphicsOpacityEffect>(widget);
		widget->setGraphicsEffect(effect);
	}
	effect->setOpacity(opacity);
}

void Round(Painter &p, QRect rect, QColor color, int radius = 0) {
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	const auto r = radius ? float64(radius) : rect.height() / 2.;
	p.drawRoundedRect(QRectF(rect), r, r);
}

void Cover(
		Painter &p,
		QRect rect,
		const QImage &image,
		int radius,
		float64 zoom = 1.) {
	if (image.isNull() || rect.isEmpty()) {
		return;
	}
	auto path = QPainterPath();
	path.addRoundedRect(QRectF(rect), radius, radius);
	auto source = QRectF(
		QPointF(),
		QSizeF(rect.size().scaled(image.size(), Qt::KeepAspectRatio)) / zoom);
	source.moveCenter(QRectF(image.rect()).center());
	p.save();
	p.setClipPath(path);
	p.drawImage(rect, image, source);
	p.restore();
}

void Text(
		Painter &p,
		QRect rect,
		const style::font &font,
		const QString &text,
		QColor color,
		Qt::Alignment alignment = Qt::AlignCenter) {
	if (rect.width() <= 0) {
		return;
	}
	p.setFont(font);
	p.setPen(color);
	p.drawText(rect, int(alignment) | Qt::TextSingleLine,
		font->elided(text, rect.width()));
}

void Plus(Painter &p, QPoint center, const QColor &color) {
	auto pen = QPen(color, st::fluidaHomeStroke);
	pen.setCapStyle(Qt::RoundCap);
	p.setPen(pen);
	const auto h = QPoint(st::fluidaHomePlusSize / 2, 0);
	const auto v = QPoint(0, st::fluidaHomePlusSize / 2);
	p.drawLine(center - h, center + h);
	p.drawLine(center - v, center + v);
}

[[nodiscard]] std::shared_ptr<const QImage> SharedMonoBannerImage() {
	static auto cached = std::weak_ptr<const QImage>();
	if (auto existing = cached.lock()) {
		return existing;
	}
	auto created = std::make_shared<QImage>(u":/fluida/Mono.png"_q);
	cached = created;
	return created;
}

class ProfileBanner final : public Ui::RpWidget {
public:
	explicit ProfileBanner(QWidget *parent);

private:
	void mouseMoveEvent(QMouseEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	bool advance(crl::time now);

	std::shared_ptr<const QImage> _image = SharedMonoBannerImage();
	Ui::Animations::Basic _wave;
	QPointF _cursor;
	QPointF _focus;
	crl::time _moved = 0;
	crl::time _frame = 0;
	float64 _strength = 0.;

};

ProfileBanner::ProfileBanner(QWidget *parent)
: RpWidget(parent)
, _wave([=](crl::time now) { return advance(now); }) {
	setObjectName(u"fluidaProfileCover"_q);
	setProperty("fluidaWindowDrag", true);
	setMouseTracking(true);
}

void ProfileBanner::mouseMoveEvent(QMouseEvent *e) {
	if (MotionEnabled() && !e->buttons()
		&& (!_wave.animating() || e->pos() != _cursor)) {
		_cursor = e->pos();
		_moved = crl::now();
		if (!_wave.animating()) {
			_focus = _cursor;
			_frame = _moved;
			_strength = 0.;
			_wave.start();
		}
	}
	RpWidget::mouseMoveEvent(e);
}

bool ProfileBanner::advance(crl::time now) {
	const auto idle = std::max(crl::time(0), now - _moved);
	const auto previous = qRound(_focus.x());
	const auto active = MotionEnabled()
		&& !isHidden()
		&& idle < kWaveFade + 3 * kWaveFollow;
	if (active) {
		const auto follow = 1. - std::exp(-float64(now - _frame) / kWaveFollow);
		_focus += (_cursor - _focus) * follow;
		const auto level = std::max(0., 1. - float64(idle) / kWaveFade);
		_strength += (level - _strength) * follow;
		_frame = now;
	}
	const auto current = qRound(_focus.x());
	const auto span = st::fluidaHomeDotSkip * kWaveColumns * 3 / 2;
	update(
		std::min(previous, current) - span,
		0,
		std::abs(current - previous) + 2 * span,
		height());
	return active;
}

void ProfileBanner::paintEvent(QPaintEvent *) {
	auto p = Painter(this);
	auto hq = PainterHighQualityEnabler(p);
	if (_image && !_image->isNull()) {
		Cover(p, rect(), *_image, st::fluidaHomeRadius);
	}
	if (!_wave.animating() || !MotionEnabled()) {
		return;
	}
	const auto pitch = st::fluidaHomeDotSkip;
	const auto span = float64(pitch * kWaveColumns);
	const auto time = (_frame - _wave.started()) / 1000.;
	const auto bend = std::clamp((_cursor.y() - _focus.y()) / span, -.3, .3);
	const auto drift = std::clamp((_cursor.x() - _focus.x()) / span, -.4, .4);
	auto mask = QPainterPath();
	mask.addRoundedRect(QRectF(rect()), st::fluidaHomeRadius, st::fluidaHomeRadius);
	p.setClipPath(mask);
	p.setPen(Qt::NoPen);
	for (auto i = -kWaveColumns; i <= kWaveColumns; ++i) {
		const auto u = i / float64(kWaveColumns);
		const auto phase = 5.6 * u - 4.8 * time;
		const auto ridge = .5 + .5 * std::cos(phase);
		const auto x = _focus.x() + span * (u - drift * u * u);
		const auto y = _focus.y() + pitch * kWaveRows
			* (.48 * std::sin(phase) + bend * (1. - u * u));
		auto color = anim::color(
			st::windowBgActive->c,
			QColor(Qt::white),
			.6 * ridge);
		for (auto j = -kWaveRows; j <= kWaveRows; ++j) {
			const auto v = j / float64(kWaveRows);
			const auto weight = 1. - u * u - v * v;
			if (weight <= 0.) {
				continue;
			}
			const auto center = QPointF(
				x + pitch * (.5 * (j & 1) + v * drift),
				y + j * pitch * (.64 + .38 * ridge));
			const auto r = st::fluidaHomeDot * (.26 + weight * (.3 + .24 * ridge));
			color.setAlphaF(_strength * weight * (.37 + .46 * ridge));
			p.setBrush(color);
			p.drawEllipse(center, r, r * (.77 + .23 * ridge));
		}
	}
}

class StoryTile final : public Button {
public:
	StoryTile(QWidget *parent, not_null<Controller*> controller);
	void setStory(not_null<Data::Story*> story, Data::StoriesContext context);
	void setReveal(float64 progress);

protected:
	void paintEvent(QPaintEvent *e) override;
	void onStateChanged(State was, StateChangeSource source) override;

private:
	StoryId _id = 0;
	Data::StoriesContext _context = { Data::StoriesContextPeer{} };
	float64 _reveal = 0.;
	Ui::Animations::Simple _hover;
	int _views = 0;
	std::shared_ptr<Data::PhotoMedia> _photo;
	std::shared_ptr<Data::DocumentMedia> _video;

};

StoryTile::StoryTile(QWidget *parent, not_null<Controller*> controller)
: Button(parent) {
	setAccessibleName(tr::lng_view_button_story(tr::now));
	setClickedCallback([=] {
		controller->openPeerStory(controller->session().user(), _id, _context);
	});
}

void StoryTile::setStory(
		not_null<Data::Story*> story,
		Data::StoriesContext context) {
	_id = story->id();
	_context = context;
	_views = story->views();
	if (const auto photo = story->photo()) {
		if (!_photo || _photo->owner() != photo) {
			_video = nullptr;
			_photo = photo->createMediaView();
			_photo->wanted(Data::PhotoSize::Thumbnail, story->fullId());
		}
	} else if (const auto video = story->document()) {
		if (!_video || _video->owner() != video) {
			_photo = nullptr;
			_video = video->createMediaView();
			_video->thumbnailWanted(story->fullId());
		}
	}
	update();
}

void StoryTile::setReveal(float64 progress) {
	_reveal = progress;
	update();
}

void StoryTile::onStateChanged(State was, StateChangeSource source) {
	Button::onStateChanged(was, source);
	update();
	if (!MotionEnabled()) {
		_hover.stop();
	} else if (isOver() != bool(was & StateFlag::Over)) {
		_hover.start(
			[=] { update(); },
			_hover.value(isOver() ? 0. : 1.),
			isOver() ? 1. : 0.,
			kStoryHover,
			anim::easeOutCubic,
			Ui::Animations::Simple::Tracking::None);
	}
}

void StoryTile::paintEvent(QPaintEvent *) {
	if (_reveal == 0.) {
		return;
	}
	auto p = Painter(this);
	auto hq = PainterHighQualityEnabler(p);
	if (_reveal < 1.) {
		p.setOpacity(_reveal);
		const auto scale = .94 + .06 * _reveal;
		p.translate(
			width() * (1. - scale) / 2.,
			st::fluidaHomeStoryRise * (1. - _reveal));
		p.scale(scale, scale);
	}
	const auto radius = st::fluidaHomeSmallRadius;
	Round(p, rect(), st::windowBgOver->c, radius);
	if (!_photo && !_video) {
		return;
	}
	auto image = _photo
		? _photo->image(Data::PhotoSize::Thumbnail)
		: _video->thumbnail();
	if (!image) {
		image = _photo ? _photo->thumbnailInline() : _video->thumbnailInline();
	}
	const auto motion = MotionEnabled();
	const auto hover = motion ? _hover.value(isOver() ? 1. : 0.) : 0.;
	if (image) {
		Cover(p, rect(), image->original(), radius, 1. + .045 * hover);
	}
	const auto light = motion ? qRound(18 * hover) : (isOver() ? 18 : 0);
	const auto glow = isOver() && isDown() ? 40 : light;
	if (glow) {
		Round(p, rect(), QColor(255, 255, 255, glow), radius);
	}
	const auto inset = st::fluidaHomeStoryGap;
	const auto pad = st::fluidaHomeTextGap;
	const auto h = st::fluidaHomeCountHeight;
	const auto &font = st::fluidaHomeCountFont;
	const auto &eye = st::fluidaHomeViews;
	const auto value = QString::number(_views);
	const auto width = std::min(
		this->width() - 2 * inset,
		font->width(value) + h + 2 * pad);
	const auto lift = qRound(st::fluidaHomeLift * hover);
	const auto pill = QRect(inset, height() - inset - h - lift, width, h);
	Round(p, pill, QColor(0, 0, 0, 174));
	eye.paintInCenter(p, QRect(pill.topLeft(), QSize(h, h)), Qt::white);
	Text(p, pill.adjusted(h, 0, -pad, 0), font, value, Qt::white);
}

class Profile final : public ProfileView {
public:
	Profile(QWidget *parent, not_null<Controller*> controller, Fn<void()> close);
	void reveal(bool login) override;

protected:
	void resizeEvent(QResizeEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;

private:
	[[nodiscard]] Button *button(QString title, Fn<void()> clicked, Paint paint);
	void setupCover();
	void setupActions();
	void setupDetails();
	void setupMusic();
	void setupStories();
	void setupGifts();
	void updateGiftsViewport();
	void selectTab(int index);
	void openAll();
	void updateReveal(float64 progress, bool login);
	void updateGallery(float64 progress);
	void positionPortrait();
	void positionIndicator(float64 progress);
	void refreshStories();
	void showMenu();
	void copyLink();
	void addStory();
	void paintMusic(Painter &p, QRect rect, bool over);
	void paintEmpty(Painter &p, QRect rect, bool over);
	void layoutPage();
	int layoutDetails(int left, int top, int width, bool compact);
	int layoutStories(int left, int top, int width, bool compact);

	const not_null<Controller*> _controller;
	const not_null<UserData*> _self;
	const Fn<void()> _close;
	Ui::ScrollArea *_scroll = nullptr;
	Ui::RpWidget *_body = nullptr;
	Ui::RpWidget *_banner = nullptr;
	Ui::RpWidget *_portrait = nullptr;
	Ui::UserpicButton *_photo = nullptr;
	Button *_chip = nullptr;
	Button *_more = nullptr;
	Button *_plus = nullptr;
	Button *_edit = nullptr;
	Button *_qr = nullptr;
	Ui::FlatLabel *_name = nullptr;
	Ui::FlatLabel *_smallName = nullptr;
	Ui::FlatLabel *_bio = nullptr;
	Ui::RpWidget *_localTag = nullptr;
	Button *_handle = nullptr;
	Button *_link = nullptr;
	Button *_music = nullptr;
	Button *_play = nullptr;
	std::array<Button*, 3> _tabs = {};
	std::array<StoryTile*, kPreviewCount> _tiles = {};
	Ui::RpWidget *_indicator = nullptr;
	Button *_all = nullptr;
	Button *_empty = nullptr;
	rpl::variable<Info::PeerGifts::Descriptor> _giftSelection;
	object_ptr<Ui::RpWidget> _gifts = { nullptr };
	Ui::Animations::Simple _arrival;
	Ui::Animations::Simple _transition;
	QPoint _portraitAt;
	QPoint _plusAt;
	QPoint _giftsAt;
	QRect _indicatorFrom;
	float64 _portraitReveal = 1.;
	int _tab = 0;
	bool _revealed = false;
	int _count = 0;
	QString _username;
	QString _song;
	QString _artist;
	FullMsgId _songId;
	std::shared_ptr<Data::DocumentMedia> _audio;
	Info::Profile::EmojiStatusPanel _status;
	std::unique_ptr<Info::Profile::Badge> _badge;
	bool _ready = false;

};

Profile::Profile(
	QWidget *parent,
	not_null<Controller*> controller,
	Fn<void()> close)
: ProfileView(parent)
, _controller(controller)
, _self(controller->session().user())
, _close(std::move(close))
, _scroll(Ui::CreateChild<Ui::ScrollArea>(this))
, _body(_scroll->setOwnedWidget(object_ptr<Ui::RpWidget>(_scroll)).data()) {
	setFocusPolicy(Qt::StrongFocus);
	_body->paintRequest() | rpl::on_next([=](QRect clip) {
		Painter(_body).fillRect(clip, ProfileBackground());
	}, lifetime());
	_self->updateFull();
	setupCover();
	setupActions();
	setupDetails();
	setupMusic();
	setupStories();
	rpl::merge(
		ProfileChanges(),
		AyuSettings::getInstance().streamerModeChanges() | rpl::to_empty
	) | rpl::on_next([=] {
		layoutPage();
	}, lifetime());
	_self->session().downloaderTaskFinished() | rpl::on_next([=] {
		for (auto i = 0; i != _count; ++i) {
			_tiles[i]->update();
		}
		if (_audio) {
			_music->update();
		}
	}, lifetime());
	_ready = true;
	layoutPage();
	updateGallery(MotionEnabled() ? 0. : 1.);
}

void Profile::reveal(bool login) {
	if (std::exchange(_revealed, true)) {
		return;
	}
	if (!MotionEnabled()) {
		updateReveal(1., login);
		return;
	}
	const auto lead = login ? kLoginLead : 0;
	updateReveal(0., login);
	_arrival.start([=](float64 t) {
		if (t > 0.) {
			updateReveal(t, login);
		}
	}, -float64(lead) / kRevealDuration, 1., lead + kRevealDuration);
}

void Profile::updateReveal(float64 progress, bool login) {
	if (login) {
		_portraitReveal = Phase(progress, 0., .72);
		positionPortrait();
		Fade(_portrait, _portraitReveal);
		Fade(_plus, Phase(progress, .18, .8));
		const auto text = Phase(progress, .09, .81);
		for (const auto widget : std::array<QWidget*, 9>{
				_name, _smallName, _handle, _localTag, _bio, _link,
				_music, _play, _badge->widget() }) {
			Fade(widget, text);
		}
		const auto actions = Phase(progress, .19, .9);
		for (const auto button : { _chip, _more, _edit, _qr, _all }) {
			Fade(button, actions);
		}
		for (const auto tab : _tabs) {
			Fade(tab, actions);
		}
		Fade(_indicator, actions);
	}
	const auto start = login ? .23 : 0.;
	updateGallery(std::max(0., (progress - start) / (1. - start)));
}

void Profile::positionPortrait() {
	const auto shift = QPoint(
		0,
		qRound(st::fluidaHomeRevealLift * (1. - _portraitReveal)));
	_portrait->move(_portraitAt + shift);
	_plus->move(_plusAt + shift);
}

void Profile::updateGallery(float64 progress) {
	for (auto i = 0; i != kPreviewCount; ++i) {
		const auto start = .12 * i;
		_tiles[i]->setReveal(Phase(progress, start, start + .76));
	}
	const auto shown = Phase(progress, 0., 1.);
	Fade(_empty, shown);
	if (_tab == kGiftsTab && _gifts) {
		const auto shift = qRound(st::fluidaHomeRevealLift * (1. - shown));
		_gifts->move(_giftsAt + QPoint(0, shift));
		updateGiftsViewport();
	}
}

void Profile::keyPressEvent(QKeyEvent *e) {
	if (e->key() == Qt::Key_Escape && _close) {
		_close();
		return;
	}
	RpWidget::keyPressEvent(e);
}

void Profile::resizeEvent(QResizeEvent *e) {
	RpWidget::resizeEvent(e);
	layoutPage();
}

Button *Profile::button(QString title, Fn<void()> clicked, Paint paint) {
	const auto result = Ui::CreateChild<Button>(_body);
	result->setAccessibleName(title);
	result->setClickedCallback(std::move(clicked));
	result->paintRequest(
	) | rpl::on_next([=, draw = std::move(paint)] {
		auto p = Painter(result);
		auto hq = PainterHighQualityEnabler(p);
		if (result->isDown()) {
			p.setOpacity(.78);
		}
		draw(p, result->rect(), result->isOver());
	}, result->lifetime());
	return result;
}

void Profile::setupCover() {
	_banner = Ui::CreateChild<ProfileBanner>(_body);

	const auto title = tr::lng_go_back(tr::now);
	_chip = button(title, _close, [=](Painter &p, QRect r, bool over) {
		Round(p, r, QColor(0, 0, 0, over ? 226 : 188));
		const auto pad = st::fluidaHomeChipPad;
		const auto icon = QRect(pad / 2, 0, r.height(), r.height());
		st::infoTopBarBackIcon.paintInCenter(p, icon, Qt::white);
		Text(p,
			r.adjusted(r.height(), 0, -pad, 0),
			st::fluidaHomeChipFont,
			title,
			Qt::white);
	});
	_chip->setToolTip(title);
	_more = button(tr::lng_profile_action_short_more(tr::now), [=] {
		showMenu();
	}, [](Painter &p, QRect r, bool over) {
		Round(p, r, QColor(0, 0, 0, over ? 226 : 188));
		p.setBrush(Qt::white);
		const auto d = st::fluidaHomeDot;
		for (auto i = -1; i <= 1; ++i) {
			p.drawEllipse(
				QPointF(r.center()) + QPointF(i * st::fluidaHomeDotSkip, 0),
				d / 2.,
				d / 2.);
		}
	});
	_more->setIsMenuButton(true);
	_portrait = Ui::CreateChild<Ui::RpWidget>(_body);
	_portrait->paintRequest() | rpl::on_next([=] {
		auto p = Painter(_portrait);
		auto hq = PainterHighQualityEnabler(p);
		Round(p, _portrait->rect(), ProfileBackground());
	}, lifetime());
	_photo = Ui::CreateChild<Ui::UserpicButton>(
		_portrait,
		_controller,
		_self,
		Ui::UserpicButton::Role::OpenPhoto,
		Ui::UserpicButton::Source::PeerPhoto,
		st::fluidaHomePhoto,
		Ui::PeerUserpicShape::Circle);
	_photo->move(st::fluidaHomeRim, st::fluidaHomeRim);
	_photo->setVideoAllowed(true);
	_photo->switchChangePhotoOverlay(true, [=](
			Ui::UserpicButton::ChosenImage chosen) {
		_photo->showCustom(base::duplicate(chosen.image));
		_self->session().api().peerPhoto().upload(
			_self,
			{
				.image = std::move(chosen.image),
				.markupDocumentId = chosen.markup.documentId,
				.markupColors = chosen.markup.colors,
				.video = std::move(chosen.video),
			});
		if (!chosen.markup.documentId) {
			_photo->showUploadProgress();
		}
	});
	_plus = button(tr::lng_story_add_button(tr::now), [=] {
		addStory();
	}, [](Painter &p, QRect r, bool over) {
		Round(p, r, ProfileBackground());
		const auto pad = st::fluidaHomeAddRim;
		Round(p,
			r.adjusted(pad, pad, -pad, -pad),
			over ? st::activeButtonBgOver->c : st::activeButtonBg->c);
		Plus(p, r.center(), st::activeButtonFg->c);
	});
	_plus->setToolTip(tr::lng_story_add_button(tr::now));
}

void Profile::setupActions() {
	const auto edit = tr::lng_group_invite_context_edit(tr::now);
	_edit = button(edit, [=] {
		_controller->showSettings(::Settings::InformationId());
	}, [=](Painter &p, QRect r, bool over) {
		const auto fg = st::activeButtonFg->c;
		Round(p, r, over ? st::activeButtonBgOver->c : st::activeButtonBg->c);
		const auto &font = st::fluidaHomeChipFont;
		const auto size = st::menuIconEdit.width();
		const auto gap = st::fluidaHomeGap;
		const auto skip = std::max(gap, (r.width() - font->width(edit) - size - gap) / 2);
		if (r.width() < 2 * gap + size + gap + font->spacew * 3) {
			st::menuIconEdit.paintInCenter(p, r, fg);
		} else {
			st::menuIconEdit.paintInCenter(p, QRect(skip, 0, size, r.height()), fg);
			Text(p, r.adjusted(skip + size + gap, 0, -skip, 0), font, edit, fg);
		}
	});
	_qr = button(tr::lng_group_invite_context_qr(tr::now), [=] {
		Ui::DefaultShowFillPeerQrBoxCallback(_controller->uiShow(), _self);
	}, [](Painter &p, QRect r, bool over) {
		Round(p, r, over ? st::windowBgRipple->c : st::windowBgOver->c);
		st::menuIconQrCode.paintInCenter(p, r, st::windowFg->c);
	});
	_qr->setToolTip(tr::lng_group_invite_context_qr(tr::now));
}

void Profile::setupDetails() {
	_name = Ui::CreateChild<Ui::FlatLabel>(_body, st::fluidaHomeName);
	_smallName = Ui::CreateChild<Ui::FlatLabel>(
		_body,
		st::fluidaHomeCompactName);
	_bio = Ui::CreateChild<Ui::FlatLabel>(_body, st::fluidaHomeBio);
	for (const auto label : { _name, _smallName, _bio }) {
		label->setSelectable(true);
		label->setTryMakeSimilarLines(false);
	}
	_badge = std::make_unique<Info::Profile::Badge>(
		_body,
		st::fluidaHomeBadge,
		&_self->session(),
		Info::Profile::BadgeContentForPeer(_self),
		&_status,
		[=] {
			return _controller->isGifPausedAtLeastFor(
				::Window::GifPauseReason::Layer);
		});
	_badge->setPremiumClickCallback([=] {
		_status.show(_controller, _badge->widget(), _badge->sizeTag());
	});
	_badge->updated() | rpl::on_next([=] {
		layoutPage();
	}, lifetime());
	_localTag = Ui::CreateChild<Ui::RpWidget>(_body);
	_localTag->setAccessibleName(tr::lng_fluida_profile_badge(tr::now));
	_localTag->paintRequest() | rpl::on_next([=] {
		auto p = Painter(_localTag);
		auto hq = PainterHighQualityEnabler(p);
		const auto fg = st::windowActiveTextFg->c;
		auto bg = fg;
		bg.setAlphaF(.12);
		const auto r = _localTag->rect();
		Round(p, r, bg);
		const auto pad = st::fluidaHomeChipPad;
		Text(p,
			r.adjusted(pad, 0, -pad, 0),
			st::fluidaHomeLocalTag,
			_localTag->accessibleName(),
			fg);
	}, lifetime());
	_handle = button(QString(), [=] {
		if (_username.isEmpty()) {
			_controller->showSettings(::Settings::InformationId());
		} else {
			copyLink();
		}
	}, [=](Painter &p, QRect r, bool over) {
		Text(p,
			r,
			st::fluidaHomeUsername,
			_handle->accessibleName(),
			over ? st::windowActiveTextFg->c : st::windowSubTextFg->c,
			Qt::AlignVCenter | Qt::AlignLeft);
	});
	_link = button(tr::lng_context_copy_link(tr::now), [=] {
		copyLink();
	}, [=](Painter &p, QRect r, bool over) {
		const auto &icon = st::menuIconLink;
		const auto fg = st::windowActiveTextFg->c;
		icon.paintInCenter(p,
			QRect(0, 0, icon.width(), r.height()),
			over ? fg : st::windowSubTextFg->c);
		Text(p,
			r.adjusted(icon.width() + st::fluidaHomeGap, 0, 0, 0),
			st::fluidaHomeLinkFont,
			_self->session().createInternalLink(_username),
			over ? st::windowFg->c : fg,
			Qt::AlignVCenter | Qt::AlignLeft);
	});
	_link->setToolTip(tr::lng_context_copy_link(tr::now));
	Info::Profile::NameValue(_self) | rpl::on_next([=](const QString &name) {
		_name->setText(name);
		_smallName->setText(name);
		layoutPage();
	}, lifetime());
	Info::Profile::UsernameValue(
		_self,
		true
	) | rpl::on_next([=](const TextWithEntities &username) {
		_username = username.text.mid(1);
		_handle->setAccessibleName(_username.isEmpty()
			? tr::lng_settings_username_add(tr::now)
			: username.text);
		_handle->update();
		_link->update();
		layoutPage();
	}, lifetime());
	Info::Profile::AboutValue(
		_self
	) | rpl::on_next([=](const TextWithEntities &bio) {
		_bio->setMarkedText(bio);
		_bio->setVisible(!bio.text.isEmpty());
		layoutPage();
	}, lifetime());
}

void Profile::copyLink() {
	if (!_username.isEmpty() && !AyuSettings::getInstance().streamerMode()) {
		TextUtilities::SetClipboardText({
			_self->session().createInternalLinkFull(_username),
		});
		_controller->showToast(tr::lng_username_copied(tr::now));
	}
}

void Profile::setupMusic() {
	_music = button(tr::lng_media_saved_music_your(tr::now), [=] {
		_controller->showSection(Info::Saved::MakeMusic(_self));
	}, [=](Painter &p, QRect r, bool over) {
		paintMusic(p, r, over);
	});
	_play = button(tr::lng_shortcuts_media_play_pause(tr::now), [=] {
		if (_audio) {
			Media::Player::instance()->playPause(AudioMsgId(_audio->owner(), _songId));
		}
	}, [=](Painter &p, QRect r, bool over) {
		if (!_audio) {
			return;
		}
		const auto state = Media::Player::instance()->getState(AudioMsgId::Type::Song);
		const auto pause = (state.id.audio() == _audio->owner())
			&& (state.id.contextId() == _songId)
			&& Media::Player::ShowPauseIcon(state.state);
		auto bg = st::windowFg->c;
		bg.setAlpha(over ? 48 : 25);
		Round(p, r, bg);
		(pause ? st::fluidaHomePause : st::fluidaHomePlay).paintInCenter(p, r);
	});
	Media::Player::instance()->updatedNotifier(
	) | rpl::on_next([=](const Media::Player::TrackState &state) {
		if (_audio && state.id.type() == AudioMsgId::Type::Song) {
			_play->update();
		}
	}, lifetime());
	if (Data::SavedMusic::Supported(_self->id)) {
		Data::SavedMusicList(
			_self,
			nullptr,
			1
		) | rpl::on_next([=](const Data::SavedMusicSlice &data) {
			const auto item = data.size() ? data[0].get() : nullptr;
			const auto media = item ? item->media() : nullptr;
			if (const auto document = media ? media->document() : nullptr) {
				const auto song = Ui::Text::FormatSongNameFor(document).composedName();
				_song = song.title;
				_artist = song.performer;
				_songId = item->fullId();
				_audio = document->createMediaView();
				_audio->thumbnailWanted(_songId);
			} else {
				_audio = nullptr;
			}
			layoutPage();
			_music->update();
			_play->update();
		}, lifetime());
	}
}

void Profile::paintMusic(Painter &p, QRect r, bool over) {
	if (!_audio) {
		return;
	}
	Round(p,
		r,
		over ? st::windowBgRipple->c : st::windowBgOver->c,
		st::fluidaHomeMusicRadius);
	const auto size = st::fluidaHomeMusicArt;
	const auto pad = (r.height() - size) / 2;
	const auto art = QRect(pad, pad, size, size);
	if (const auto image = _audio->thumbnail()) {
		Cover(p, art, image->original(), st::fluidaHomeArtRadius);
	} else {
		Round(p, art, st::windowBg->c, st::fluidaHomeArtRadius);
		Text(p, art, st::fluidaHomeUsername, u"♫"_q, st::windowActiveTextFg->c);
	}
	const auto left = size + pad + st::fluidaHomeGap;
	const auto end = st::fluidaHomePlaySize + 2 * st::fluidaHomeGap;
	const auto text = r.adjusted(left, pad, -end, -pad);
	const auto height = text.height() / 2;
	Text(p,
		_artist.isEmpty() ? text : text.adjusted(0, 0, 0, -height),
		st::fluidaHomeMusicTitle,
		_song,
		st::windowFg->c,
		Qt::AlignLeft | Qt::AlignVCenter);
	Text(p,
		text.adjusted(0, height, 0, 0),
		st::fluidaHomeArtist,
		_artist,
		st::windowSubTextFg->c,
		Qt::AlignLeft | Qt::AlignVCenter);
}

void Profile::setupStories() {
	const auto labels = std::array{
		tr::lng_media_type_stories(tr::now),
		tr::lng_search_tab_archive(tr::now),
		tr::lng_media_type_gifts(tr::now),
	};
	for (auto i = 0; i != int(_tabs.size()); ++i) {
		const auto title = labels[i];
		_tabs[i] = button(title, [=] {
			selectTab(i);
		}, [=](Painter &p, QRect r, bool over) {
			const auto &font = (width() < st::fluidaHomeWide)
				? st::fluidaHomeCompactTabFont
				: st::fluidaHomeTabFont;
			Text(p,
				r,
				font,
				title,
				(i == _tab || over) ? st::windowFg->c : st::windowSubTextFg->c);
		});
	}
	_indicator = Ui::CreateChild<Ui::RpWidget>(_body);
	_indicator->setAttribute(Qt::WA_TransparentForMouseEvents);
	_indicator->paintRequest() | rpl::on_next([=] {
		auto p = Painter(_indicator);
		auto hq = PainterHighQualityEnabler(p);
		Round(p, _indicator->rect(), st::activeButtonBg->c);
	}, _indicator->lifetime());
	_all = button(tr::lng_admin_log_show_all(tr::now), [=] {
		openAll();
	}, [](Painter &p, QRect r, bool over) {
		st::menuIconShowAll.paintInCenter(
			p,
			r,
			over ? st::windowActiveTextFg->c : st::windowSubTextFg->c);
	});
	_all->setToolTip(_all->accessibleName());
	for (auto &tile : _tiles) {
		tile = Ui::CreateChild<StoryTile>(_body, _controller);
	}
	_empty = button(tr::lng_story_add_button(tr::now), [=] {
		if (_tab == 0 && Media::Stories::CanPostStory(_self)) {
			addStory();
		} else {
			openAll();
		}
	}, [=](Painter &p, QRect r, bool over) {
		paintEmpty(p, r, over);
	});

	auto &stories = _self->owner().stories();
	rpl::merge(
		stories.sourceChanged(),
		stories.itemsChanged()
	) | rpl::on_next([=](PeerId peer) {
		if (peer == _self->id) {
			refreshStories();
		}
	}, lifetime());
	stories.albumIdsChanged(
	) | rpl::on_next([=](Data::StoryAlbumIdsKey album) {
		const auto id = (_tab == kArchiveTab)
			? Data::kStoriesAlbumIdArchive
			: Data::kStoriesAlbumIdSaved;
		if (album.peerId == _self->id && album.albumId == id) {
			refreshStories();
		}
	}, lifetime());
	using Flag = Data::StoryUpdate::Flag;
	_self->session().changes().storyUpdates(
		Flag::Edited | Flag::ViewsChanged
	) | rpl::on_next([=](const Data::StoryUpdate &update) {
		if (update.story->fullId().peer == _self->id) {
			refreshStories();
		}
	}, lifetime());
	if (!stories.albumIdsCountKnown(_self->id, Data::kStoriesAlbumIdSaved)) {
		stories.albumIdsLoadMore(_self->id, Data::kStoriesAlbumIdSaved);
	}
	if (_self->hasActiveStories() && !stories.source(_self->id)) {
		stories.requestPeerStories(_self);
	}
	refreshStories();
}

void Profile::openAll() {
	if (_tab == kGiftsTab) {
		_controller->showSection(Info::PeerGifts::Make(_self));
	} else {
		_controller->showSection(Info::Stories::Make(
			_self,
			(_tab == kArchiveTab)
				? Data::kStoriesAlbumIdArchive
				: Data::kStoriesAlbumIdSaved));
	}
}

void Profile::setupGifts() {
	auto gifts = Info::PeerGifts::MakePeerGiftsInner(
		_body,
		_controller,
		_self,
		_giftSelection.value());
	_gifts = std::move(gifts.widget);
	std::move(gifts.descriptorChanges) | rpl::on_next([=](
			Info::PeerGifts::Descriptor descriptor) {
		_giftSelection = descriptor;
	}, _gifts->lifetime());
	_gifts->heightValue() | rpl::skip(1) | rpl::on_next([=] {
		if (_tab == kGiftsTab) {
			crl::on_main(this, [=] { layoutPage(); });
		}
	}, _gifts->lifetime());
	_scroll->scrollTopChanges() | rpl::on_next([=] {
		updateGiftsViewport();
	}, _gifts->lifetime());
}

void Profile::updateGiftsViewport() {
	if (_gifts && _tab == kGiftsTab) {
		const auto top = _scroll->scrollTop() - _gifts->y();
		_gifts->setVisibleTopBottom(top, top + _scroll->height());
	}
}

void Profile::selectTab(int index) {
	if (index == _tab) {
		if (!_transition.animating()) {
			openAll();
		}
		return;
	}
	if (_arrival.animating()) {
		_arrival.stop();
		updateReveal(1., true);
	}
	_transition.stop();
	_indicatorFrom = _indicator->geometry();
	_tab = index;
	if (_tab == kGiftsTab && !_gifts) {
		setupGifts();
	} else if (_tab == kArchiveTab) {
		auto &stories = _self->owner().stories();
		if (!stories.albumIdsCountKnown(_self->id, Data::kStoriesAlbumIdArchive)) {
			stories.albumIdsLoadMore(_self->id, Data::kStoriesAlbumIdArchive);
		}
	}
	const auto animate = MotionEnabled();
	if (animate) {
		_transition.start([=](float64 t) {
			positionIndicator(t);
			updateGallery(t);
		}, 0., 1., kTabDuration);
	}
	refreshStories();
	updateGallery(animate ? 0. : 1.);
}

void Profile::positionIndicator(float64 progress) {
	const auto target = _tabs[_tab]->geometry();
	const auto thickness = st::fluidaHomeIndicator;
	const auto forward = target.x() > _indicatorFrom.x();
	const auto lead = Phase(progress, 0., .87);
	const auto trail = Phase(progress, .14, 1.);
	const auto left = anim::interpolate(
		_indicatorFrom.x(),
		target.x(),
		forward ? trail : lead);
	const auto right = anim::interpolate(
		_indicatorFrom.right(),
		target.right(),
		forward ? lead : trail);
	_indicator->setGeometry(
		left,
		target.bottom() + 1 - thickness,
		right - left + 1,
		thickness);
}

void Profile::refreshStories() {
	const auto previous = base::take(_count);
	if (_tab == kGiftsTab) {
		layoutPage();
		return;
	}
	auto &stories = _self->owner().stories();
	const auto archive = (_tab == kArchiveTab);
	const auto albumId = archive
		? Data::kStoriesAlbumIdArchive
		: Data::kStoriesAlbumIdSaved;
	auto added = std::array<StoryId, kPreviewCount>();
	const auto add = [&](StoryId id, Data::StoriesContext context) {
		if (std::find(added.begin(), added.end(), id) != added.end()) {
			return;
		}
		const auto result = stories.lookup({ _self->id, id });
		if (result && ((*result)->photo() || (*result)->document())) {
			added[_count] = id;
			_tiles[_count++]->setStory(*result, context);
		}
	};
	const auto &album = stories.albumIds(_self->id, albumId);
	for (const auto id : Data::RespectingPinned(album)) {
		add(id, { Data::StoriesContextAlbum{ albumId } });
		if (_count == kPreviewCount) {
			break;
		}
	}
	if (const auto source = stories.source(_self->id); !archive && source) {
		for (auto i = source->ids.rbegin(); i != source->ids.rend(); ++i) {
			if (_count == kPreviewCount) {
				break;
			}
			add(i->id, { Data::StoriesContextPeer{} });
		}
	}
	layoutPage();
	if (!previous && _count && _revealed
		&& !_arrival.animating()
		&& !_transition.animating()
		&& MotionEnabled()) {
		updateGallery(0.);
		_arrival.start([=](float64 t) {
			updateGallery(t);
		}, 0., 1., kTabDuration);
	}
}

void Profile::addStory() {
	if (!_plus->isDisabled() && Media::Stories::CanPostStory(_self)) {
		Media::Stories::PostStory(_controller, _self, {
			.setLoading = crl::guard(this, [=](bool loading) {
				_plus->setDisabled(loading);
				_empty->setDisabled(loading);
			}),
		});
	}
}

void Profile::paintEmpty(Painter &p, QRect r, bool over) {
	const auto radius = st::fluidaHomeSmallRadius;
	Round(p, r, over ? st::windowBgRipple->c : st::windowBgOver->c, radius);
	const auto h = st::fluidaHomeAction;
	const auto gap = st::fluidaHomeGap;
	const auto archive = (_tab == kArchiveTab);
	const auto canPost = !archive && Media::Stories::CanPostStory(_self);
	const auto top = (r.height() - h - 2 * st::fluidaHomeUsernameHeight) / 2;
	const auto icon = QRect((r.width() - h) / 2, top, h, h);
	if (canPost) {
		Round(p, icon, st::activeButtonBg->c);
		Plus(p, icon.center(), st::activeButtonFg->c);
	} else {
		st::menuIconStoriesArchiveSection.paintInCenter(
			p,
			icon,
			st::windowActiveTextFg->c);
	}
	auto line = QRect(0, top + h + gap, r.width(), st::fluidaHomeUsernameHeight);
	Text(p,
		line,
		st::fluidaHomeTabFont,
		_empty->accessibleName(),
		st::windowFg->c);
	line.translate(0, line.height());
	Text(p,
		line,
		st::fluidaHomeArtist,
		(archive && !_self->owner().stories().albumIdsCountKnown(
			_self->id,
			Data::kStoriesAlbumIdArchive))
			? tr::lng_profile_loading(tr::now)
			: tr::lng_stories_empty(tr::now),
		st::windowSubTextFg->c);
}

void Profile::showMenu() {
	const auto menu = new Ui::PopupMenu(this, st::popupMenuWithIcons);
	menu->deleteOnHide(true);
	menu->addAction(_edit->accessibleName(), [=] {
		_controller->showSettings(::Settings::InformationId());
	}, &st::menuIconEdit);
	menu->addAction(_photo->accessibleName(), [=] {
		if (const auto popup = _photo->showChangePhotoMenu()) {
			popup->setFocus();
		}
	}, &st::menuIconPhotoSet);
	if (!_username.isEmpty() && !AyuSettings::getInstance().streamerMode()) {
		menu->addAction(tr::lng_context_copy_link(tr::now), [=] {
			copyLink();
		}, &st::menuIconLink);
	}
	menu->addSeparator();
	menu->addAction(tr::lng_media_type_stories(tr::now), [=] {
		_controller->showSection(Info::Stories::Make(_self));
	}, &st::menuIconStoriesArchiveSection);
	if (_audio) {
		menu->addAction(tr::lng_media_saved_music_your(tr::now), [=] {
			_controller->showSection(Info::Saved::MakeMusic(_self));
		}, &st::menuIconFave);
	}
	menu->addAction(tr::lng_go_back(tr::now), _close, &st::menuIconCancel);
	menu->popup(_more->mapToGlobal(QPoint(0, _more->height())));
}

void Profile::layoutPage() {
	if (!_ready || width() <= 0) {
		return;
	}
	_scroll->setGeometry(rect());
	const auto compact = width() < st::fluidaHomeWide;
	const auto stack = width() < st::fluidaHomeStack;
	const auto gap = st::fluidaHomeGap;
	const auto pad = compact ? st::fluidaHomeSmallInset : st::fluidaHomeInset;
	const auto frame = std::min(width(), st::fluidaHomeMaxWidth);
	const auto x = (width() - frame) / 2;
	const auto side = stack ? pad + st::fluidaHomeTextGap : st::fluidaHomeCompactSide;
	const auto left = x + (compact ? side : st::fluidaHomeLeft);
	const auto right = x + frame - (compact ? side : st::fluidaHomeRight);
	const auto banner = compact ? st::fluidaHomeSmallBanner : st::fluidaHomeBanner;
	_banner->setGeometry(x + pad, pad, frame - 2 * pad, banner);
	const auto chip = st::fluidaHomeChip;
	const auto inset = pad + (compact ? gap : st::fluidaHomeChipInset);
	const auto chipWidth = std::max(
		st::fluidaHomeChipWidth,
		st::fluidaHomeChipFont->width(_chip->accessibleName())
			+ chip + 2 * st::fluidaHomeChipPad);
	const auto menuLeft = x + frame - inset - chip;
	_chip->setGeometry(
		x + inset,
		inset,
		std::min(chipWidth, menuLeft - x - inset - gap),
		chip);
	_more->setGeometry(menuLeft, inset, chip, chip);
	const auto rim = st::fluidaHomeRim;
	const auto photo = st::fluidaHomePhoto.photoSize;
	const auto center = pad + banner - st::fluidaHomeLift;
	const auto top = center - photo / 2;
	const auto outer = photo + 2 * rim;
	_portraitAt = QPoint(left - rim, top - rim);
	_portrait->resize(outer, outer);
	const auto plus = st::fluidaHomeAddSize + 2 * st::fluidaHomeAddRim;
	const auto offset = int(base::SafeRound(photo / std::sqrt(8.)));
	_plusAt = QPoint(
		left + photo / 2 + offset - plus / 2,
		center + offset - plus / 2);
	_plus->resize(plus, plus);
	positionPortrait();
	_plus->setVisible(Media::Stories::CanPostStory(_self));
	const auto actionTop = pad + banner + (compact ? gap : st::fluidaHomeActionTop);
	const auto action = st::fluidaHomeAction;
	const auto showQr = !AyuSettings::getInstance().streamerMode();
	const auto actionRight = right + (compact ? 0 : st::fluidaHomeTextGap);
	const auto editRight = actionRight - (showQr ? action + gap : 0);
	const auto editWidth = std::clamp(
		editRight - left - photo - gap,
		action,
		compact ? st::fluidaHomeCompactActionWidth : st::fluidaHomeActionWidth);
	_edit->setGeometry(editRight - editWidth, actionTop, editWidth, action);
	_qr->setVisible(showQr);
	_qr->setGeometry(actionRight - action, actionTop, action, action);

	const auto column = stack
		? right - left
		: compact
		? std::clamp(
			(right - left) / 3,
			st::fluidaHomeCompactContent,
			st::fluidaHomeContent)
		: st::fluidaHomeContent;
	const auto detailsBottom = layoutDetails(
		left,
		top + photo + (compact ? gap : st::fluidaHomePhotoGap),
		column,
		compact);
	const auto gallery = stack
		? left
		: left + column + (compact ? side : st::fluidaHomeColumnGap);
	const auto galleryTop = stack
		? detailsBottom + gap
		: actionTop + action - st::fluidaHomeTextGap;
	const auto storiesBottom = layoutStories(
		gallery,
		galleryTop,
		right - gallery,
		compact);
	_body->resize(width(), std::max(
		height(),
		std::max(storiesBottom, detailsBottom) + pad + gap));
	updateGiftsViewport();
}

int Profile::layoutDetails(int left, int top, int width, bool compact) {
	const auto name = compact ? _smallName : _name;
	const auto badge = _badge->widget();
	const auto reserve = badge
		? badge->width() + st::fluidaHomeBadge.position.x()
		: 0;
	_name->setVisible(!compact);
	_smallName->setVisible(compact);
	name->resizeToNaturalWidth(std::max(width - reserve, 0));
	name->move(left, top);
	if (badge) {
		badge->move(
			left + name->width() + st::fluidaHomeBadge.position.x(),
			top + (name->height() - badge->height()) / 2);
	}
	const auto gap = compact ? st::fluidaHomeGap : st::fluidaHomeDetailGap;
	const auto handle = !AyuSettings::getInstance().streamerMode();
	top += name->height();
	_handle->setVisible(handle);
	if (handle) {
		_handle->setGeometry(left, top, width, st::fluidaHomeUsernameHeight);
		top += _handle->height();
	}
	_localTag->setVisible(ProfileBadgeEnabled());
	if (!_localTag->isHidden()) {
		const auto tag = st::fluidaHomeLocalTag->width(_localTag->accessibleName());
		top += st::fluidaHomeTextGap;
		_localTag->setGeometry(
			left,
			top,
			std::min(width, tag + 2 * st::fluidaHomeChipPad),
			st::fluidaHomeLocalHeight);
		top += _localTag->height();
	}
	if (!_bio->isHidden()) {
		top += gap;
		_bio->resizeToWidth(width);
		_bio->move(left, top);
		top += _bio->height();
	}
	_music->setVisible(_audio != nullptr);
	_play->setVisible(_audio != nullptr);
	if (_audio) {
		top += gap;
		const auto h = st::fluidaHomeMusicHeight;
		const auto side = st::fluidaHomePlaySize;
		const auto inset = (h - side) / 2;
		_music->setGeometry(left, top, width, h);
		_play->setGeometry(left + width - inset - side, top + inset, side, side);
		top += h;
	}
	_link->setVisible(handle && !_username.isEmpty());
	if (!_link->isHidden()) {
		top += gap;
		_link->setGeometry(left, top, width, st::fluidaHomeLinkHeight);
		top += _link->height();
	}
	return top;
}

int Profile::layoutStories(int left, int top, int width, bool compact) {
	const auto gap = compact ? st::fluidaHomeGap : st::fluidaHomeTabGap;
	const auto &font = compact
		? st::fluidaHomeCompactTabFont
		: st::fluidaHomeTabFont;
	const auto tabHeight = st::fluidaHomeTabHeight;
	const auto allWidth = st::fluidaHomeChip;
	_all->setGeometry(
		left + width - allWidth,
		top + tabHeight - allWidth,
		allWidth,
		allWidth);
	auto x = left;
	auto available = width - allWidth - int(_tabs.size()) * gap;
	auto remaining = int(_tabs.size());
	for (const auto tab : _tabs) {
		const auto natural = font->width(tab->accessibleName()) + st::fluidaHomeTextGap;
		const auto w = std::min(natural, available / remaining--);
		tab->setGeometry(x, top, w, tabHeight);
		tab->update();
		x += w + gap;
		available -= w;
	}
	positionIndicator(_transition.value(1.));
	top += tabHeight + st::fluidaHomeStoryTop;
	const auto skip = st::fluidaHomeStoryGap;
	const auto tileWidth = (width - (kPreviewCount - 1) * skip) / kPreviewCount;
	const auto h = std::clamp(
		tileWidth * st::fluidaHomeStoryHeight / st::fluidaHomeStoryWidth,
		st::fluidaHomeStoryMin,
		st::fluidaHomeStoryHeight);
	for (auto i = 0; i != kPreviewCount; ++i) {
		_tiles[i]->setVisible(i < _count);
		_tiles[i]->setGeometry(left + i * (tileWidth + skip), top, tileWidth, h);
	}
	if (_gifts) {
		_gifts->setVisible(_tab == kGiftsTab);
	}
	_empty->setVisible(!_count && _tab != kGiftsTab);
	if (_tab == kGiftsTab && _gifts) {
		_giftsAt = QPoint(left, top);
		_gifts->move(_giftsAt);
		if (_gifts->width() != width) {
			_gifts->resizeToWidth(width);
		}
		return top + _gifts->height();
	}
	if (!_count) {
		_empty->setAccessibleName((_tab == kArchiveTab)
			? tr::lng_stories_archive_title(tr::now)
			: Media::Stories::CanPostStory(_self)
			? tr::lng_story_add_button(tr::now)
			: tr::lng_media_type_stories(tr::now));
		_empty->setGeometry(left, top, width, h);
		_empty->update();
	}
	return top + h;
}

} // namespace

object_ptr<ProfileView> CreateProfile(
		not_null<QWidget*> parent,
		not_null<::Window::SessionController*> controller,
		Fn<void()> close) {
	return object_ptr<Profile>(parent, controller, std::move(close));
}

} // namespace Ayu::Fluida
