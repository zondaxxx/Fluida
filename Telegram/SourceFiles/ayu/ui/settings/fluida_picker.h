#pragma once

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Window {
class Controller;
} // namespace Window

namespace Settings {

void ShowFluidaSetup(not_null<Window::Controller*> controller);
void SetupFluidaPicker(
	not_null<Ui::RpWidget*> raw,
	not_null<Window::Controller*> controller);

} // namespace Settings
