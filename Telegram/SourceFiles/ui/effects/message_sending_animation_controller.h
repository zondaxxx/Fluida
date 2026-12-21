/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/unique_qptr.h"
#include "ui/effects/message_sending_animation_common.h"

// AyuGram includes
#include "base/timer.h"


namespace HistoryView {
class Element;
} // namespace HistoryView

namespace Media::Audio {
class Track;
} // namespace Media::Audio

namespace Window {
class SessionController;
} // namespace Window

namespace Ui {

class RpWidget;
struct ChatPaintContext;

struct MessageSendingReveal {
	[[nodiscard]] static float64 Slide(float64 progress);
	[[nodiscard]] static float64 Rise(float64 progress);

	crl::time duration = 0;
	Fn<int(int height, int lift, float64 progress)> height;
};

class MessageSendingAnimationController final {
public:
	explicit MessageSendingAnimationController(
		not_null<Window::SessionController*> controller);
	~MessageSendingAnimationController();

	struct SendingTarget {
		Fn<std::optional<QPoint>(bool live)> globalTopLeft;
		rpl::producer<> changes;
		rpl::producer<> revealChanges;
		Fn<HistoryView::Element*()> view;
		Fn<Ui::ChatPaintContext()> paintContext;
	};
	struct SendingInfoTo {
		rpl::producer<std::optional<QPoint>> globalEndTopLeft;
		rpl::producer<std::optional<QPoint>> globalLiveTopLeft;
		Fn<HistoryView::Element*()> view;
		Fn<Ui::ChatPaintContext()> paintContext;
	};

	void appendSending(MessageSendingAnimationFrom from);
	void appendRecording(
		PeerId peer,
		int64 bytes,
		bool video,
		const RecordingSnapshot &snapshot);
	[[nodiscard]] std::optional<MessageSendingReveal> startAnimation(
		SendingTarget &&target,
		bool textFlightOnly = false);
	void startPendingTextFlights(
		const std::vector<not_null<HistoryView::Element*>> &views,
		Fn<void(not_null<HistoryItem*>)> start);
	void dropPendingSnapshot(not_null<HistoryItem*> item);

	[[nodiscard]] bool hasAnimatedMessage(not_null<HistoryItem*> item) const;
	[[nodiscard]] bool checkExpectedType(not_null<HistoryItem*> item);

	void clear();

private:
	struct Pending {
		MessageSendingAnimationFrom from;
		base::unique_qptr<RpWidget> snapshot;
	};
	struct PendingRecording {
		PeerId peer;
		int64 bytes = 0;
		bool video = false;
		RecordingSnapshot snapshot;
		base::unique_qptr<RpWidget> preview;
	};

	void subscribeToDestructions();
	void playSentSound(not_null<HistoryItem*> item);

	const not_null<Window::SessionController*> _controller;
	std::unique_ptr<Media::Audio::Track> _sentSound;
	std::optional<PendingRecording> _recording;
	base::Timer _expireRecording;
	base::flat_map<MsgId, Pending> _itemSendPending;

	base::flat_map<
		not_null<HistoryItem*>,
		base::unique_qptr<RpWidget>> _processing;

	rpl::lifetime _lifetime;

};

} // namespace Ui
