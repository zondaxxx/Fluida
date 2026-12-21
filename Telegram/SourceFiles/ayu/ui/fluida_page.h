#pragma once

#include "base/object_ptr.h"
#include "settings/settings_type.h"

namespace Ui {
class SettingsButton;
} // namespace Ui

namespace Info {
class WrapWidget;
} // namespace Info

namespace Window {
class Controller;
class SectionMemento;
class SectionWidget;
class SessionController;
} // namespace Window

namespace Ayu::Fluida {

enum class Page : uchar {
	None,
	Profile,
	Settings,
};

[[nodiscard]] bool ApplyWithReveal(
	not_null<Window::Controller*> window,
	not_null<QWidget*> trigger,
	Fn<bool()> apply);
void InitLayout(not_null<Window::SessionController*> controller);
[[nodiscard]] Page PageFor(not_null<Window::SectionMemento*> memento);
[[nodiscard]] Page PageFor(Window::SectionWidget *widget);
[[nodiscard]] Info::WrapWidget *SettingsDetailsFor(
	not_null<Info::WrapWidget*> menu);
void BindSettingsButton(::Ui::SettingsButton *button, ::Settings::Type target);
[[nodiscard]] object_ptr<Window::SectionWidget> CreatePage(
	not_null<QWidget*> parent,
	not_null<Window::SessionController*> controller,
	not_null<Window::SectionMemento*> memento,
	const QRect &geometry);

} // namespace Ayu::Fluida
