/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "storage/storage_shared_media.h"

namespace Storage {

void SharedMedia::fireUpdate(
		Key key,
		SharedMediaType type,
		const SparseIdsSliceUpdate &update) {
	_sliceUpdated.fire(SharedMediaSliceUpdate(
		key.peerId,
		key.topicRootId,
		key.monoforumPeerId,
		type,
		update));
}

void SharedMedia::add(SharedMediaAddNew &&query) {
	const auto add = [&](Key key) {
		for (auto index = 0; index != kSharedMediaTypeCount; ++index) {
			const auto type = static_cast<SharedMediaType>(index);
			if (query.types.test(type)) {
				const auto i = _lists.find(key);
				if (i == end(_lists)) {
					return;
				}
				const auto update = i->second[index].applyNew(query.messageId);
				fireUpdate(key, type, update);
			}
		}
	};
	const auto key = Key{ query.peerId };
	_lists.try_emplace(key);
	add(key);
	if (query.topicRootId) {
		add({ query.peerId, query.topicRootId });
	}
	if (query.monoforumPeerId) {
		add({ query.peerId, MsgId(), query.monoforumPeerId });
	}
}

void SharedMedia::add(SharedMediaAddExisting &&query) {
	const auto key = Key{
		query.peerId,
		query.topicRootId,
		query.monoforumPeerId,
	};
	_lists.try_emplace(key);
	for (auto index = 0; index != kSharedMediaTypeCount; ++index) {
		const auto type = static_cast<SharedMediaType>(index);
		if (query.types.test(type)) {
			const auto i = _lists.find(key);
			if (i == end(_lists)) {
				return;
			}
			const auto update = i->second[index].applyExisting(
				query.messageId,
				query.noSkipRange,
				query.incrementCount);
			fireUpdate(key, type, update);
		}
	}
}

void SharedMedia::add(SharedMediaAddSlice &&query) {
	Expects(IsValidSharedMediaType(query.type));

	const auto key = Key{
		query.peerId,
		query.topicRootId,
		query.monoforumPeerId,
	};
	const auto index = static_cast<int>(query.type);
	const auto update = _lists[key][index].applySlice(
		query.messageIds,
		query.noSkipRange,
		query.count);
	fireUpdate(key, query.type, update);
}

void SharedMedia::remove(SharedMediaRemoveOne &&query) {
	const auto removeByIt = [&](const auto i) {
		for (auto index = 0; index != kSharedMediaTypeCount; ++index) {
			auto type = static_cast<SharedMediaType>(index);
			if (query.types.test(type)) {
				i->second[index].removeOne(query.messageId, query.onlyMatched);
			}
		}
	};
	const auto peerIt = _lists.find({ query.peerId, MsgId(0) });
	if (peerIt != end(_lists)) {
		removeByIt(peerIt);
	}
	const auto topicIt = query.topicRootId
		? _lists.find({ query.peerId, query.topicRootId })
		: end(_lists);
	if (topicIt != end(_lists)) {
		removeByIt(topicIt);
	}
	const auto monoforumPeerIt = query.monoforumPeerId
		? _lists.find({ query.peerId, MsgId(), query.monoforumPeerId })
		: end(_lists);
	if (monoforumPeerIt != end(_lists)) {
		removeByIt(monoforumPeerIt);
	}
	_oneRemoved.fire(std::move(query));
}

void SharedMedia::remove(SharedMediaRemoveAll &&query) {
	auto peerIt = _lists.lower_bound({
		query.peerId,
		query.topicRootId,
		query.monoforumPeerId,
	});
	while (peerIt != end(_lists)
		&& peerIt->first.peerId == query.peerId
		&& (!query.topicRootId
			|| peerIt->first.topicRootId == query.topicRootId)
		&& (!query.monoforumPeerId
			|| peerIt->first.monoforumPeerId == query.monoforumPeerId)) {
		for (auto index = 0; index != kSharedMediaTypeCount; ++index) {
			auto type = static_cast<SharedMediaType>(index);
			if (query.types.test(type)) {
				peerIt->second[index].removeAll();
			}
		}
		++peerIt;
	}
	_allRemoved.fire(std::move(query));
}

void SharedMedia::invalidate(SharedMediaInvalidateBottom &&query) {
	auto peerIt = _lists.lower_bound({ query.peerId, MsgId(0) });
	while (peerIt != end(_lists) && peerIt->first.peerId == query.peerId) {
		for (auto index = 0; index != kSharedMediaTypeCount; ++index) {
			peerIt->second[index].invalidateBottom();
		}
		++peerIt;
	}
	_bottomInvalidated.fire(std::move(query));
}

void SharedMedia::unload(SharedMediaUnloadThread &&query) {
	_lists.erase({ query.peerId, query.topicRootId, query.monoforumPeerId });
}

void SharedMedia::unload(SharedMediaUnloadAllTopics &&query) {
	auto peerIt = _lists.lower_bound({ query.peerId, MsgId(0) });
	while (peerIt != end(_lists) && peerIt->first.peerId == query.peerId) {
		if (peerIt->first.topicRootId) {
			peerIt = _lists.erase(peerIt);
		} else {
			++peerIt;
		}
	}
}

rpl::producer<SharedMediaResult> SharedMedia::query(SharedMediaQuery &&query) const {
	Expects(IsValidSharedMediaType(query.key.type));

	auto peerIt = _lists.find({
		query.key.peerId,
		query.key.topicRootId,
		query.key.monoforumPeerId,
	});
	if (peerIt != _lists.end()) {
		auto index = static_cast<int>(query.key.type);
		return peerIt->second[index].query(SparseIdsListQuery(
			query.key.messageId,
			query.limitBefore,
			query.limitAfter));
	}
	return [](auto consumer) {
		consumer.put_done();
		return rpl::lifetime();
	};
}

SharedMediaResult SharedMedia::snapshot(const SharedMediaQuery &query) const {
	Expects(IsValidSharedMediaType(query.key.type));

	auto peerIt = _lists.find({
		query.key.peerId,
		query.key.topicRootId,
		query.key.monoforumPeerId,
	});
	if (peerIt != _lists.end()) {
		auto index = static_cast<int>(query.key.type);
		return peerIt->second[index].snapshot(SparseIdsListQuery(
			query.key.messageId,
			query.limitBefore,
			query.limitAfter));
	}
	return {};
}

bool SharedMedia::empty(const SharedMediaKey &key) const {
	Expects(IsValidSharedMediaType(key.type));

	auto peerIt = _lists.find({
		key.peerId,
		key.topicRootId,
		key.monoforumPeerId,
	});
	if (peerIt != _lists.end()) {
		auto index = static_cast<int>(key.type);
		return peerIt->second[index].empty();
	}
	return true;
}

rpl::producer<SharedMediaSliceUpdate> SharedMedia::sliceUpdated() const {
	return _sliceUpdated.events();
}

rpl::producer<SharedMediaRemoveOne> SharedMedia::oneRemoved() const {
	return _oneRemoved.events();
}

rpl::producer<SharedMediaRemoveAll> SharedMedia::allRemoved() const {
	return _allRemoved.events();
}

rpl::producer<SharedMediaInvalidateBottom> SharedMedia::bottomInvalidated() const {
	return _bottomInvalidated.events();
}

} // namespace Storage
