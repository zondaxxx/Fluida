/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/effects/message_sending_history.h"

#include "history/view/history_view_element.h"
#include "history/history_item.h"

#include "styles/style_window.h"

// AyuGram includes
#include "ayu/ui/fluida.h"
#include "history/view/media/history_view_media.h"
#include "ui/chat/chat_style.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/text/text_isolated_emoji.h"


namespace Ui {
namespace {

constexpr auto kIncomingDuration = crl::time(230);

[[nodiscard]] bool AnimateIncoming(not_null<HistoryView::Element*> view) {
	const auto item = view->data();
	return Ayu::Fluida::Enabled()
		&& !anim::Disabled()
		&& !PowerSaving::On(PowerSaving::kAnimations)
		&& !PowerSaving::On(PowerSaving::kChatEffects)
		&& !item->out()
		&& !view->hasOutLayout()
		&& item->isRegular()
		&& !item->isService()
		&& !item->isPost()
		&& !item->isSponsored()
		&& !item->media()
		&& !item->emptyText()
		&& !view->isolatedEmoji()
		&& !view->onlyCustomEmoji()
		&& item->reactions().empty()
		&& !view->Get<HistoryView::UnreadBar>()
		&& !view->Get<HistoryView::ForumThreadBar>()
		&& !view->Get<HistoryView::ServicePreMessage>()
		&& view->height() <= 7 * st::normalFont->height;
}

[[nodiscard]] int RevealHeightAt(
		const ItemRevealAnimation &reveal,
		float64 progress) {
	return reveal.compute
		? reveal.compute(reveal.height, reveal.lift, progress)
		: anim::interpolate(reveal.height, 0, progress);
}

} // namespace

void ItemRevealAnimation::start(
		not_null<HistoryView::Element*> view,
		Fn<void()> callback,
		crl::time duration,
		anim::transition transition) {
	_incoming = !compute && AnimateIncoming(view);
	if (_incoming) {
		duration = kIncomingDuration;
		transition = anim::easeOutCubic;
	}
	animation.start(std::move(callback), 0., 1., duration, std::move(transition));
}

void ItemRevealAnimation::draw(
		Painter &p,
		not_null<HistoryView::Element*> view,
		const ChatPaintContext &context) const {
	if (!_incoming || !current() || context.selected() || view->media()) {
		view->draw(p, context);
		return;
	}
	const auto t = animation.value(1.);
	const auto rest = 1. - t;
	const auto scale = 1. - .12 * rest * rest * std::cos(M_PI * t);
	const auto rect = view->innerGeometry();
	const auto anchor = rtl() ? rect.topRight() : rect.topLeft();
	p.save();
	p.translate(anchor);
	p.scale(scale, scale);
	p.translate(-anchor);
	p.setOpacity(p.opacity() * (1. - rest * rest));
	view->draw(p, context);
	p.restore();
}

int ItemRevealAnimation::current() const {
	return RevealHeightAt(*this, animation.value(1.));
}

int ItemRevealLift::revealHeight() const {
	return -lift;
}

bool TooWideForTextSending(
		HistoryView::ElementChatMode mode,
		int width,
		not_null<HistoryItem*> item) {
	return !Ayu::Fluida::Enabled()
		&& (mode == HistoryView::ElementChatMode::Default)
		&& (width > st::columnMaximalWidthLeft)
		&& !item->media();
}

int StartItemReveal(
		ItemRevealAnimation &reveal,
		int height,
		Fn<int(int height, int lift, float64 progress)> compute,
		ItemRevealLift *pending,
		const HistoryItem *item) {
	reveal.compute = std::move(compute);
	reveal.height = height;
	reveal.lift = 0;
	if (!pending || !item || pending->item != item) {
		return RevealHeightAt(reveal, 0.);
	}
	const auto held = pending->revealHeight();
	if (reveal.compute) {
		reveal.lift = pending->lift;
	}
	*pending = {};
	return RevealHeightAt(reveal, 0.) - held;
}

bool LiftItemReveal(
		ItemRevealAnimation *reveal,
		ItemRevealLift *pending,
		not_null<const HistoryItem*> item,
		int lift) {
	if (lift <= 0) {
		return false;
	} else if (reveal && reveal->compute) {
		reveal->lift += lift;
		return true;
	} else if (!reveal && pending) {
		*pending = { .item = item.get(), .lift = lift };
		return true;
	}
	return false;
}

int ReleaseItemRevealLift(ItemRevealLift &pending) {
	return base::take(pending).lift;
}

} // namespace Ui
