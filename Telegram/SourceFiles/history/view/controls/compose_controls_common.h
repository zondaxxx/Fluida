/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "api/api_common.h"
#include "base/unique_qptr.h"
#include "ui/effects/animations.h"
#include "ui/text/text_entity.h"

// AyuGram includes
#include "ui/effects/message_sending_animation_common.h"


namespace Api {
enum class SendProgressType;
struct SendAction;
} // namespace Api

namespace Media::Encode {
struct VideoSource;
} // namespace Media::Encode

namespace Data {
class GroupCall;
} // namespace Data

class History;

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace HistoryView::Controls {

extern const char kOptionMacCmdReplyImmediately[];

struct ComposeInsets {
	int outer = 0;
	int left = 0;
	int gap = 0;
};

class ReplyAnimation final {
public:
	void start(
		not_null<Ui::RpWidget*> parent,
		QRect globalSource,
		QRect header,
		Fn<void()> repaint);
	void stop();
	void prepare(QPainter &p, QRect header) const;

private:
	base::unique_qptr<Ui::RpWidget> _icon;
	Ui::Animations::Simple _animation;

};

[[nodiscard]] ComposeInsets FieldInsets(bool circular);
void PaintComposeCapsule(
	QPainter &p,
	not_null<Window::SessionController*> window,
	QRect area,
	QPoint origin,
	int headerHeight,
	int sendWidth,
	bool typing,
	bool reply);

struct MessageToEdit {
	FullMsgId fullId;
	Api::SendOptions options;
	TextWithTags textWithTags;
	bool spoilered = false;
	Api::VideoCoverEdit videoCover;
};
struct VoiceToSend {
	QByteArray bytes;
	VoiceWaveform waveform;
	crl::time duration = 0;
	Api::SendOptions options;
	bool video = false;
	std::shared_ptr<::Media::Encode::VideoSource> videoSource;
	Fn<bool()> outdated;
	Ui::RecordingSnapshot snapshot;
};
struct SendActionUpdate {
	Api::SendProgressType type = Api::SendProgressType();
	int progress = 0;
	bool cancel = false;
};

enum class WriteRestrictionType {
	None,
	Rights,
	PremiumRequired,
	Frozen,
	Hidden,
};

struct WriteRestriction {
	using Type = WriteRestrictionType;

	QString text;
	QString button;
	Type type = Type::None;
	int boostsToLift = false;

	[[nodiscard]] bool empty() const {
		return (type == Type::None);
	}
	explicit operator bool() const {
		return !empty();
	}

	friend inline bool operator==(
		const WriteRestriction &a,
		const WriteRestriction &b) = default;
};

struct SetHistoryArgs {
	required<History*> history;
	std::shared_ptr<Data::GroupCall> videoStream;
	MsgId topicRootId = 0;
	PeerId monoforumPeerId = 0;
	Fn<bool()> showSlowmodeError;
	Fn<bool()> showScheduleSendError;
	Fn<Api::SendAction()> sendActionFactory;
	Fn<void(TextWithEntities, Api::SendOptions, Fn<void()>)> sendWithText;
	rpl::producer<int> slowmodeSecondsLeft;
	rpl::producer<bool> sendDisabledBySlowmode;
	rpl::producer<bool> liked;
	rpl::producer<int> minStarsCount;
	rpl::producer<WriteRestriction> writeRestriction;
	rpl::producer<bool> canSendTexts;
};

struct ReplyNextRequest {
	enum class Direction {
		Next,
		Previous,
	};
	const FullMsgId replyId;
	const Direction direction;
};

enum class ToggleCommentsState {
	Empty,
	Shown,
	Hidden,
	WithNew,
};

struct SendStarButtonEffect {
	not_null<PeerData*> from;
	int stars = 0;
};

} // namespace HistoryView::Controls
