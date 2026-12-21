#pragma once

#include "base/basic_types.h"
#include "core/version.h"

#include <QtCore/QRegularExpression>

namespace Ayu::Fluida {

[[nodiscard]] inline QString WithAppName(QString text) {
	static const auto kAppNamePattern = QRegularExpression(
		uR"((?<![\w@/])(?:Telegram|AyuGram|Телеграмм?(?:[ауе]|ом)?))"
		uR"((?:\h+Desktop)?(?!\w|\.\w))"_q);
	text.replace(kAppNamePattern, AppDisplayName.utf16());
	return text;
}

} // namespace Ayu::Fluida
