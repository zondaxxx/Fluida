#pragma once

#include "base/object_ptr.h"
#include "ui/rp_widget.h"

namespace Window {
class SessionController;
} // namespace Window

namespace Ayu::Fluida {

class ProfileView : public ::Ui::RpWidget {
public:
	using ::Ui::RpWidget::RpWidget;
	virtual void reveal(bool login) = 0;
};

[[nodiscard]] object_ptr<ProfileView> CreateProfile(
	not_null<QWidget*> parent,
	not_null<::Window::SessionController*> controller,
	Fn<void()> close);

} // namespace Ayu::Fluida
