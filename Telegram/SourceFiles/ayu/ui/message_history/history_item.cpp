// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/message_history/history_item.h"

#include "api/api_text_entities.h"
#include "ayu/data/entities.h"
#include "ayu/ui/message_history/history_inner.h"
#include "ayu/utils/ayu_mapper.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_file_origin.h"
#include "data/data_forum_topic.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/view/history_view_element.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "ui/text/text_utilities.h"
#include "ui/basic_click_handlers.h"

namespace MessageHistory {
namespace {

constexpr auto kMaxDiffTokens = 400;

[[nodiscard]] std::vector<QString> TokenizeDiff(const QString &text) {
	auto tokens = std::vector<QString>();
	auto i = 0;
	const auto n = text.size();
	while (i < n) {
		const auto start = i;
		const auto space = text[i].isSpace();
		while (i < n && text[i].isSpace() == space) {
			++i;
		}
		tokens.push_back(text.mid(start, i - start));
	}
	return tokens;
}

} // namespace

TextWithEntities BuildInlineDiff(
		const QString &previous,
		const QString &current) {
	if (previous.isEmpty() || previous == current) {
		return tr::marked(current);
	}
	const auto oldTokens = TokenizeDiff(previous);
	const auto newTokens = TokenizeDiff(current);
	const auto n = int(oldTokens.size());
	const auto m = int(newTokens.size());
	if (n > kMaxDiffTokens || m > kMaxDiffTokens) {
		return tr::marked(current);
	}
	const auto cols = m + 1;
	auto dp = std::vector<int>(std::size_t(n + 1) * std::size_t(cols), 0);
	for (auto i = n - 1; i >= 0; --i) {
		for (auto j = m - 1; j >= 0; --j) {
			const auto idx = std::size_t(i) * cols + j;
			if (oldTokens[i] == newTokens[j]) {
				dp[idx] = dp[std::size_t(i + 1) * cols + (j + 1)] + 1;
			} else {
				dp[idx] = std::max(
					dp[std::size_t(i + 1) * cols + j],
					dp[std::size_t(i) * cols + (j + 1)]);
			}
		}
	}
	auto result = tr::marked();
	auto i = 0;
	auto j = 0;
	const auto appendMarked = [&](const QString &chunk, bool removed, bool added) {
		if (chunk.isEmpty()) {
			return;
		}
		const auto offset = int(result.text.size());
		result.text.append(chunk);
		const auto length = int(chunk.size());
		if (removed) {
			result.entities.push_back(EntityInText(
				EntityType::StrikeOut,
				offset,
				length));
		} else if (added) {
			result.entities.push_back(EntityInText(
				EntityType::Bold,
				offset,
				length));
			result.entities.push_back(EntityInText(
				EntityType::Underline,
				offset,
				length));
		}
	};
	while (i < n && j < m) {
		if (oldTokens[i] == newTokens[j]) {
			appendMarked(newTokens[j], false, false);
			++i;
			++j;
		} else if (dp[std::size_t(i + 1) * cols + j]
				>= dp[std::size_t(i) * cols + (j + 1)]) {
			appendMarked(oldTokens[i], !oldTokens[i].trimmed().isEmpty(), false);
			++i;
		} else {
			appendMarked(newTokens[j], false, !newTokens[j].trimmed().isEmpty());
			++j;
		}
	}
	while (i < n) {
		appendMarked(oldTokens[i], !oldTokens[i].trimmed().isEmpty(), false);
		++i;
	}
	while (j < m) {
		appendMarked(newTokens[j], false, !newTokens[j].trimmed().isEmpty());
		++j;
	}
	return result;
}

OwnedItem::OwnedItem(std::nullptr_t) {
}

OwnedItem::OwnedItem(
	not_null<HistoryView::ElementDelegate*> delegate,
	not_null<HistoryItem*> data)
: _data(data)
, _view(_data->createView(delegate)) {
}

OwnedItem::OwnedItem(OwnedItem &&other)
: _data(base::take(other._data))
, _view(base::take(other._view)) {
}

OwnedItem &OwnedItem::operator=(OwnedItem &&other) {
	if (this != &other) {
		// destroy() fires itemRemoved, so members must be updated first.
		const auto old = base::take(_data);
		_data = base::take(other._data);
		_view = base::take(other._view);
		if (old) {
			old->destroy();
		}
	}
	return *this;
}

OwnedItem::~OwnedItem() {
	clearView();
	if (_data) {
		_data->destroy();
	}
}

void OwnedItem::refreshView(
	not_null<HistoryView::ElementDelegate*> delegate) {
	_view = _data->createView(delegate);
}

void OwnedItem::clearView() {
	_view = nullptr;
}

void GenerateItems(
	not_null<HistoryView::ElementDelegate*> delegate,
	not_null<History*> history,
	const AyuMessageBase &message,
	Fn<void(OwnedItem item, TimeId sentDate, MsgId)> callback,
	const QString &previousText) {
	const auto owner = &history->owner();
	const auto from = [&]() -> PeerData* {
		if (const auto user = owner->userLoaded(message.fromId)) {
			return user;
		} else if (const auto channel = owner->channelLoaded(message.fromId)) {
			return channel;
		}
		return owner->chatLoaded(message.fromId);
	}();
	const auto date = message.entityCreateDate;
	const auto addPart = [&](
			not_null<HistoryItem*> item,
			TimeId sentDate = 0,
			MsgId realId = MsgId()) {
		return callback(OwnedItem(delegate, item), sentDate, realId);
	};

	const auto makeSimpleTextMessage = [&](TextWithEntities &&text) {
		auto flags = MessageFlags(MessageFlag::AdminLogEntry);
		if (from) {
			flags |= MessageFlag::HasFromId;
		} else {
			flags |= MessageFlag::HasPostAuthor;
		}
		if (!message.postAuthor.empty()) {
			flags |= MessageFlag::HasPostAuthor;
		}
		const auto postAuthor = !message.postAuthor.empty()
			? QString::fromStdString(message.postAuthor)
			: from
			? QString()
			: u"unknown user: %1"_q.arg(message.fromId);
		return history->makeMessage({
			.id = history->nextNonHistoryEntryId(),
			.flags = flags,
			.from = from ? from->id : PeerId(),
			.date = date,
			.postAuthor = postAuthor,
		}, std::move(text), MTP_messageMediaEmpty());
	};

	const auto sentDate = (message.date != date) ? TimeId(message.date) : 0;
	const auto addSimpleTextMessage = [&](TextWithEntities &&text) {
		addPart(makeSimpleTextMessage(std::move(text)), sentDate);
	};

	const auto currentText = QString::fromStdString(message.text);
	if (!previousText.isEmpty() && previousText != currentText) {
		addSimpleTextMessage(BuildInlineDiff(previousText, currentText));
		return;
	}
	auto textAndEntities = tr::marked(currentText);
	const auto entities = AyuMapper::deserializeTextWithEntities(
		message.textEntities);
	textAndEntities.entities = Api::EntitiesFromMTP(
		&history->session(),
		entities.v);
	addSimpleTextMessage(std::move(textAndEntities));
}

} // namespace MessageHistory
