#pragma once

#include <QtCore/QStringView>

namespace Window {
class SessionController;
} // namespace Window

namespace Ayu::Fluida {

inline constexpr auto kFluidaReleaseTag = "v1.1.0";

[[nodiscard]] bool IsNewerReleaseTag(
	QStringView latestTag,
	QStringView currentTag);
void CheckForUpdates(Window::SessionController *controller, bool manual);
void ScheduleStartupUpdateCheck();

} // namespace Ayu::Fluida
