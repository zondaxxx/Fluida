#pragma once

class MainWidget;
class QPoint;
class QPixmap;

namespace Ayu::Fluida {

void ShowWelcome(
	not_null<MainWidget*> main,
	QPoint origin,
	QPixmap login);

} // namespace Ayu::Fluida
