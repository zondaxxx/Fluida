/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "window/window_filters_menu.h"

#include "api/api_chat_filters.h"
#include "apiwrap.h"
#include "base/call_delayed.h"
#include "base/event_filter.h"
#include "base/options.h"
#include "base/platform/base_platform_info.h"
#include "base/qt/qt_key_modifiers.h"
#include "boxes/filters/edit_filter_box.h"
#include "boxes/choose_filter_box.h"
#include "boxes/premium_limits_box.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/ui_integration.h"
#include "data/data_chat_filters.h"
#include "data/data_peer_values.h"
#include "data/data_premium_limits.h"
#include "data/data_session.h"
#include "data/data_unread_value.h"
#include "data/data_user.h"
#include "info/profile/info_profile_values.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mainwindow.h"
#include "menu/menu_mark_as_read.h"
#include "settings/sections/settings_folders.h"
#include "storage/storage_media_prepare.h"
#include "ui/boxes/confirm_box.h"
#include "ui/widgets/menu/menu_add_action_callback_factory.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/wrap/vertical_layout_reorder.h"
#include "ui/filter_icons.h"
#include "ui/filter_title_icon.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/screen_reader_mode.h"
#include "ui/unread_badge_paint.h"
#include "ui/ui_utility.h"
#include "window/window_controller.h"
#include "window/window_filters_favorite.h"
#include "window/window_main_menu.h"
#include "window/window_peer_menu.h"
#include "window/window_session_controller.h"

#include <QtGui/QtEvents>

#include "styles/style_menu_icons.h"
#include "styles/style_widgets.h"
#include "styles/style_window.h"

// AyuGram includes
#include "ayu/ayu_settings.h"
#include "ayu/ui/fluida.h"
#include "ayu/ui/fluida_page.h"
#include "ayu/ui/liquid_glass.h"
#include "boxes/contacts_box.h"
#include "calls/calls_box_controller.h"
#include "info/info_memento.h"
#include "info/stories/info_stories_widget.h"
#include "mainwidget.h"
#include "settings/sections/settings_information.h"
#include "ui/abstract_button.h"
#include "ui/userpic_view.h"
#include "ui/widgets/tooltip.h"


namespace Window {
namespace {

constexpr auto kNavigationDuration = crl::time(300);
constexpr auto kMenuOpenDuration = crl::time(230);
constexpr auto kMenuHoverDuration = crl::time(150);

[[nodiscard]] bool AnimateNavigation() {
	return !anim::Disabled() && !PowerSaving::On(PowerSaving::kAnimations);
}

struct NavigationPosition {
	float64 circle = 0.;
	float64 marker = 0.;
};

void PaintUnreadDot(QPainter &p, QPoint center, bool muted) {
	const auto radius = st::fluidaSidebarDot / 2.;
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(st::sideBarBg->c, st::lineWidth));
	p.setBrush(muted ? st::sideBarIconFg->c : st::windowBgActive->c);
	p.drawEllipse(QPointF(center), radius, radius);
}

[[nodiscard]] int AvatarSize(int row) {
	return std::clamp(
		row - 6 * st::lineWidth,
		st::lineWidth,
		st::fluidaSidebarAvatar);
}

void PopupAtButton(
		not_null<Ui::PopupMenu*> popup,
		not_null<Ui::RpWidget*> button) {
	const auto outer = button->parentWidget();
	popup->setForcedVerticalOrigin(Ui::PopupMenu::VerticalOrigin::Top);
	const auto skip = st::fluidaFolderInset;
	const auto padding = popup->st().scrollPadding;
	const auto height = std::min(
		popup->st().maxHeight,
		popup->menu()->height() + padding.top() + padding.bottom());
	const auto preferred = button->y()
		+ (button->height() - st::fluidaSidebarButton) / 2;
	const auto top = std::clamp(
		preferred,
		skip,
		std::max(skip, outer->height() - height - skip));
	const auto left = button->width() - popup->st().shadow.blurRadius;
	popup->popup(outer->mapToGlobal(QPoint(left, top)));
}

class NavigationButton final : public Ui::AbstractButton {
public:
	using AbstractButton::AbstractButton;

	void setSecondaryAction(Fn<void()> action) {
		_secondary = std::move(action);
		setAcceptBoth();
		addClickHandler([=](Qt::MouseButton button) {
			if (button == Qt::RightButton) {
				const auto callback = _secondary;
				callback();
			}
		});
	}

	void trackMenu(not_null<Ui::PopupMenu*> menu) {
		setExpanded(true);
		menu->animatePhaseValue() | rpl::on_next([=](
				Ui::PopupMenu::AnimatePhase phase) {
			if (phase == Ui::PopupMenu::AnimatePhase::StartHide) {
				setExpanded(false);
			}
		}, menu->lifetime());
		menu->setDestroyedCallback(crl::guard(this, [=] { setExpanded(false); }));
	}

	[[nodiscard]] float64 menuProgress() const {
		return _unfold.value(_expanded ? 1. : 0.);
	}

	Qt::FocusPolicy accessibilityFocusPolicy() override {
		return Qt::TabFocus;
	}

	[[nodiscard]] float64 iconScale(float64 t, bool selected) const {
		if (t >= 1.) {
			return 1.;
		} else if (!selected) {
			return std::lerp(_scaleFrom, 1., anim::easeOutCubic(1., t));
		} else if (t < .25) {
			return std::lerp(_scaleFrom, .9, anim::sineInOut(1., t / .25));
		} else if (t < .6) {
			return std::lerp(.9, 1.1, anim::sineInOut(1., (t - .25) / .35));
		}
		return std::lerp(1.1, 1., anim::sineInOut(1., (t - .6) / .4));
	}

	void captureScale(float64 t, bool selected) {
		_scaleFrom = iconScale(t, selected);
	}

private:
	void setExpanded(bool open) {
		if (_expanded == open) {
			return;
		}
		_expanded = open;
		if (AnimateNavigation()) {
			_unfold.start(
				[=] { update(); },
				open ? 0. : 1.,
				open ? 1. : 0.,
				kMenuOpenDuration,
				anim::easeOutCubic);
		} else {
			_unfold.stop();
			update();
		}
	}

	void contextMenuEvent(QContextMenuEvent *e) override {
		if (!_secondary) {
			AbstractButton::contextMenuEvent(e);
			return;
		}
		e->accept();
		if (e->reason() != QContextMenuEvent::Mouse) {
			const auto callback = _secondary;
			callback();
		}
	}

	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}

	Ui::Animations::Simple _unfold;
	bool _expanded = false;
	Fn<void()> _secondary;
	float64 _scaleFrom = 1.;

};

template <typename Button>
void SetupFolderBadge(
		Button *button,
		not_null<Main::Session*> session,
		FilterId id,
		const QString &name,
		bool locked) {
	rpl::combine(
		Data::UnreadStateValue(session, id),
		Data::IncludeMutedCounterFoldersValue(),
		AyuSettings::getInstance().hideNotificationCountersValue()
	) | rpl::on_next([=](
			const Dialogs::UnreadState &state,
			bool includeMuted,
			bool hidden) {
		const auto muted = state.chatsMuted + state.marksMuted;
		const auto count = hidden
			? 0
			: state.chats + state.marks - (includeMuted ? 0 : muted);
		button->setBadge(
			!count ? QString() : (count > 999) ? u"99+"_q : QString::number(count),
			includeMuted && count == muted);
		if (!locked) {
			button->setAccessibleName(count
				? tr::lng_filter_unread_chats(
					tr::now,
					lt_count,
					count,
					lt_text,
					name)
				: name);
		}
	}, button->lifetime());
}

class SwitcherAction : public Ui::Menu::Action {
public:
	SwitcherAction(
		not_null<Ui::Menu::Menu*> parent,
		const QString &label,
		bool active,
		bool locked,
		Fn<void()> callback)
	: Action(parent, parent->st(), label, std::move(callback), nullptr, nullptr)
	, _locked(locked) {
		setCheckable(!locked);
		setChecked(active);
		selects() | rpl::on_next([=](const Ui::Menu::CallbackData &data) {
			if (AnimateNavigation()) {
				_hover.start(
					[=] { update(); },
					data.selected ? 0. : 1.,
					data.selected ? 1. : 0.,
					kMenuHoverDuration,
					anim::easeOutCubic);
			} else {
				_hover.stop();
				update();
			}
		}, lifetime());
	}

	void setBadge(const QString &badge, bool muted) {
		_badge = badge;
		_muted = muted;
		update();
	}

	QString accessibilityName() override {
		return accessibleName();
	}

private:
	virtual void paintIcon(QPainter &p, QPoint center, QColor color) = 0;

	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		const auto &style = st();
		const auto active = isChecked();
		const auto hover = _hover.value(isSelected() ? 1. : 0.);
		const auto inset = st::fluidaFolderInset;
		const auto radius = st::fluidaFolderRadius;
		const auto accent = st::windowActiveTextFg->c;
		const auto color = active ? accent : st::windowSubTextFg->c;
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.fillRect(rect(), style.itemBg);
		auto bg = active ? st::windowBgActive->c : style.itemFg->c;
		bg.setAlpha(qRound(active ? (32 + 16 * hover) : 18 * hover));
		p.setBrush(bg);
		p.drawRoundedRect(
			rect().adjusted(inset, st::lineWidth, -inset, -st::lineWidth),
			radius,
			radius);
		const auto center = style.itemPadding.left() / 2 + inset / 2;
		const auto pivot = QPoint(
			style::RightToLeft() ? width() - center : center,
			height() / 2);
		p.save();
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.translate(pivot);
		p.scale(1. + .1 * hover, 1. + .1 * hover);
		p.translate(-pivot);
		paintIcon(p, pivot, color);
		p.restore();
		p.setPen(_locked ? style.itemFgDisabled : style.itemFg);
		paintText(p);
		const auto skip = style.itemIconPosition.x();
		if (_locked) {
			st::menuIconLock.paint(
				p,
				width() - skip - st::menuIconLock.width(),
				(height() - st::menuIconLock.height()) / 2,
				width());
		} else if (!_badge.isEmpty()) {
			auto badge = Ui::UnreadBadgeStyle();
			badge.muted = _muted;
			if (style::RightToLeft()) {
				badge.align = style::al_left;
			}
			Ui::PaintUnreadBadge(
				p,
				_badge,
				style::RightToLeft() ? skip : width() - skip,
				(height() - badge.size) / 2,
				badge);
		} else if (active) {
			const auto x = style::RightToLeft() ? center : width() - center;
			const auto half = st::fluidaFolderChevron.width();
			const auto y = height() / 2;
			p.setPen(QPen(accent, st::lineWidth * 2, Qt::SolidLine, Qt::RoundCap));
			p.drawLine(x - half, y, x - half / 3, y + half * 2 / 3);
			p.drawLine(x - half / 3, y + half * 2 / 3, x + half, y - half * 2 / 3);
		}
	}

	const bool _locked;
	Ui::Animations::Simple _hover;
	QString _badge;
	bool _muted = false;

};

class FolderAction final : public SwitcherAction {
public:
	FolderAction(
		not_null<Ui::Menu::Menu*> parent,
		not_null<Main::Session*> session,
		const Data::ChatFilter &filter,
		bool active,
		bool locked,
		Fn<void()> callback)
	: SwitcherAction(
		parent,
		filter.id() ? filter.titleText().text : tr::lng_filters_all(tr::now),
		active,
		locked,
		std::move(callback))
	, _icon(Ui::LookupFilterIcon(filter.id()
		? Ui::ComputeFilterIcon(filter)
		: Ui::FilterIcon::All).tabs) {
		if (locked) {
			setAccessibleName(
				tr::lng_sr_folder_locked(tr::now, lt_text, text()));
			setAccessibleDescription(tr::lng_sr_folder_locked_about(tr::now));
		}
		if (filter.id()) {
			setTitle(session, filter);
		}
		SetupFolderBadge(this, session, filter.id(), text(), locked);
	}

private:
	void setTitle(
			not_null<Main::Session*> session,
			const Data::ChatFilter &filter) {
		_iconLifetime.destroy();
		const auto title = filter.title();
		const auto icon = Ui::ResolveFilterTitleIcon(
			session,
			filter,
			title,
			this,
			_iconLifetime,
			[=] { setTitle(session, filter); });
		_emoji = Ui::MakeFilterEmojiIcon(
			this,
			icon,
			title.isStatic,
			[] { return On(PowerSaving::kEmojiChat); });
		setMarkedText(
			Ui::FilterTitleWithoutIcon(title.text, icon),
			QString(),
			Core::TextContext({
				.session = session,
				.repaint = [=] { update(); },
				.customEmojiLoopLimit = title.isStatic ? -1 : 0,
			}));
	}

	void paintIcon(QPainter &p, QPoint center, QColor color) override {
		const auto target = QRect(
			center - QPoint(_icon->width() / 2, _icon->height() / 2),
			_icon->size());
		if (!_emoji || !_emoji(p, target, color)) {
			_icon->paintInCenter(p, target, color);
		}
	}

	const not_null<const style::icon*> _icon;
	Ui::FilterEmojiIconPaint _emoji;
	rpl::lifetime _iconLifetime;

};

class AccountAction final : public SwitcherAction {
public:
	AccountAction(
		not_null<Ui::Menu::Menu*> parent,
		not_null<Main::Session*> session,
		bool active,
		bool locked,
		Fn<void()> callback)
	: SwitcherAction(
		parent,
		session->user()->name(),
		active,
		locked,
		std::move(callback))
	, _session(base::make_weak(session)) {
		session->downloaderTaskFinished(
		) | rpl::on_next([=] { update(); }, lifetime());
		rpl::combine(
			Info::Profile::NameValue(session->user()),
			AyuSettings::getInstance().hideNotificationCountersValue(),
			rpl::single(rpl::empty) | rpl::then(
				session->data().unreadBadgeChanges())
		) | rpl::on_next([=](const QString &name, bool hidden, auto) {
			const auto strong = _session.get();
			if (!strong) {
				return;
			}
			const auto &data = strong->data();
			const auto count = (active || hidden || locked)
				? 0
				: data.unreadWithMentionsBadge();
			if (text() != name) {
				setText(name);
			}
			setMarkedText(TextWithEntities{ name }, QString());
			setAccessibleName(count
				? name + u", "_q + tr::lng_sr_chat_unread(tr::now, lt_count, count)
				: name);
			setBadge(
				!count ? QString() : (count > 999) ? u"99+"_q : QString::number(count),
				data.unreadWithMentionsBadgeMuted());
		}, lifetime());
	}

private:
	void paintIcon(QPainter &p, QPoint center, QColor color) override {
		if (const auto session = _session.get()) {
			const auto size = st::mainMenuAccountSize;
			session->user()->paintUserpic(
				p,
				_view,
				center.x() - size / 2,
				center.y() - size / 2,
				size,
				true);
		}
	}

	base::weak_ptr<Main::Session> _session;
	Ui::PeerUserpicView _view;

};

void SetupAccountsMenu(
		not_null<NavigationButton*> profile,
		not_null<SessionController*> controller) {
	const auto popup = profile->lifetime().make_state<QPointer<Ui::PopupMenu>>();
	profile->setSecondaryAction([=] {
		if (*popup) {
			(*popup)->hideMenu();
			return;
		} else if (AyuSettings::getInstance().streamerMode()
			|| Core::App().passcodeLocked()) {
			return;
		}
		const auto menu = Ui::CreateChild<Ui::PopupMenu>(
			profile,
			st::fluidaFolderPopup);
		*popup = menu;
		auto &domain = controller->session().domain();
		const auto close = [=] { menu->hideMenu(true); };
		rpl::merge(
			domain.accountsChanges(),
			domain.maxAccountsChanges() | rpl::to_empty,
			Core::App().passcodeLockChanges() | rpl::to_empty,
			AyuSettings::getInstance().streamerModeChanges() | rpl::to_empty
		) | rpl::on_next(close, menu->lifetime());

		const auto afterHide = [=](Fn<void(bool)> action) {
			return [=] {
				const auto separate = base::IsCtrlPressed();
				const auto delay = AnimateNavigation() ? menu->st().duration : 0;
				base::call_delayed(delay, profile, [=] {
					if (!Core::App().passcodeLocked()
						&& !AyuSettings::getInstance().streamerMode()) {
						action(separate);
					}
				});
			};
		};
		const auto limit = domain.maxAccounts();
		auto count = 0;
		for (const auto account : domain.orderedAccounts()) {
			account->sessionChanges(
			) | rpl::on_next(close, menu->lifetime());
			const auto session = account->maybeSession();
			if (!session) {
				continue;
			}
			const auto active = (session == &controller->session());
			const auto locked = (++count > limit) && !active;
			const auto choose = crl::guard(session, [=](bool separate) {
				if (active) {
					return;
				} else if (locked) {
					controller->show(Box(AccountsLimitBox, &controller->session()));
				} else if (const auto window = Core::App().separateWindowFor(account)) {
					window->activate();
				} else if (separate) {
					Core::App().ensureSeparateWindowFor(account);
				} else {
					session->domain().maybeActivate(account);
				}
			});
			menu->addAction(base::make_unique_q<AccountAction>(
				menu->menu(),
				session,
				active,
				locked,
				afterHide(choose)));
		}
		if (count < Main::Domain::kPremiumMaxAccounts) {
			menu->addSeparator();
			menu->addAction(
				tr::lng_menu_add_account(tr::now),
				afterHide([=](bool separate) {
					Settings::AddAccount(controller, separate);
				}),
				&st::menuIconAddAccount);
		}
		profile->trackMenu(menu);
		PopupAtButton(menu, profile);
	});
}

void PaintFilterBackground(
		QPainter &p,
		not_null<QWidget*> widget,
		bool active) {
	const auto rect = widget->rect();
	if (!Ayu::LiquidGlassActive(widget)) {
		p.fillRect(rect, active ? st::sideBarBgActive : st::sideBarBg);
		return;
	}
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.fillRect(rect, Ayu::GlassTint(st::sideBarBg->c, 130));
	if (active) {
		p.setCompositionMode(QPainter::CompositionMode_SourceOver);
		Ayu::PaintGlassSelection(
			p,
			rect,
			Ayu::GlassTint(st::sideBarBgActive->c, 175));
	}
}

// The folder tabs container, exposed as a list to screen readers.
class TabListLayout final : public Ui::VerticalLayout {
public:
	using Ui::VerticalLayout::VerticalLayout;

	QAccessible::Role accessibilityRole() override {
		return QAccessible::List;
	}
	Qt::FocusPolicy accessibilityFocusPolicy() override {
		// Let the accessibility layer decide focusability (like PopupMenu),
		// exposing the list as focusable in screen-reader mode.
		return Qt::ClickFocus;
	}
	std::optional<Qt::Orientation> accessibilityOrientation() const override {
		// The folders strip is a vertically stacked list.
		return Qt::Vertical;
	}
	bool accessibilitySelectionList() const override {
		// Opt in to the single-selection list behaviour (selection interface +
		// container focus forwarding to the active folder). Other List-role
		// widgets (e.g. message history) must not get this.
		return true;
	}
	std::vector<not_null<QWidget*>> accessibilityChildWidgets() const override {
		// Report the tab buttons in visual (row) order, which can differ from
		// the QObject child order after a drag-reorder. This override lives
		// here, on the one VerticalLayout that exposes an accessibility role,
		// rather than in the base class: a role-less VerticalLayout gets no
		// custom accessible interface, so it would never call this anyway, and
		// the widely-used base type keeps Qt's default child enumeration.
		auto result = std::vector<not_null<QWidget*>>();
		const auto rows = count();
		result.reserve(rows);
		for (auto i = 0; i != rows; ++i) {
			result.push_back(widgetAt(i).get());
		}
		return result;
	}
};

} // namespace

FiltersMenu::FiltersMenu(
	not_null<Ui::RpWidget*> parent,
	not_null<SessionController*> session)
: _session(session)
, _navigation(Ayu::Fluida::Enabled())
, _parent(parent)
, _outer(_parent)
, _menu(&_outer, TextWithEntities(), st::windowFiltersMainMenu)
, _scroll(&_outer)
, _container(
	_scroll.setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(&_scroll))) {

	_drag.timer.setCallback([=] {
		const auto id = _drag.filterId;
		if (id >= 0 && (!_navigation || _foldersMenu)) {
			if (_foldersMenu) {
				_foldersMenu->hideMenu();
			}
			_session->setActiveChatsFilter(id);
		}
	});
	setup();
}

FiltersMenu::~FiltersMenu() = default;

bool FiltersMenu::hasNavigation() const {
	return _navigation;
}

void FiltersMenu::setupNavigation() {
	using Filter = Dialogs::ChatTypeFilter;
	const auto controller = _session;
	_menu.hide();
	_scroll.hide();
	_outer.setVisualTabOrder(true);
	_outer.setProperty("fluidaWindowDrag", true);
	auto buttons = std::vector<NavigationButton*>();
	const auto active = _outer.lifetime().make_state<NavigationButton*>();
	const auto animation = _outer.lifetime().make_state<Ui::Animations::Simple>();
	const auto origin = _outer.lifetime().make_state<NavigationPosition>();
	const auto position = [=] {
		const auto target = float64((*active)->geometry().center().y());
		const auto t = animation->value(1.);
		const auto travel = anim::easeOutCubic(1., std::min(t / .8, 1.));
		return NavigationPosition{
			.circle = std::lerp(origin->circle, target, travel),
			.marker = std::lerp(origin->marker, target, anim::easeOutCubic(1., t)),
		};
	};
	const auto overlay = _outer.lifetime().make_state<
		rpl::variable<NavigationButton*>>(nullptr);
	controller->window().layerShownValue(
	) | rpl::on_next([=](bool shown) {
		if (!shown) {
			*overlay = nullptr;
		}
	}, _outer.lifetime());
	const auto add = [&](
			const QString &label,
			const style::icon &icon,
			Fn<void()> callback,
			bool avatar = false) {
		const auto button = Ui::CreateChild<NavigationButton>(&_outer);
		buttons.push_back(button);
		button->setAccessibleName(label);
		button->setPointerCursor(true);
		if (callback) {
			button->setClickedCallback([=, callback = std::move(callback)] {
				crl::on_main(button, [=] {
					if (controller->window().isLayerShown()) {
						*overlay = button;
					}
				});
				callback();
			});
		}
		Ui::InstallTooltip(button, [=] { return label; });
		const auto view = avatar
			? button->lifetime().make_state<Ui::PeerUserpicView>()
			: nullptr;
		button->paintOn([=, glyph = &icon](QPainter &p) {
			auto size = std::min(st::fluidaSidebarButton, button->height());
			const auto center = button->rect().center();
			p.setRenderHint(QPainter::Antialiasing);
			p.setPen(Qt::NoPen);
			if (button->isOver() || button->isDown() || button->hasFocus()) {
				auto bg = st::sideBarIconFg->c;
				bg.setAlpha(button->isDown() ? 58 : 30);
				p.setBrush(bg);
				p.drawEllipse(center, size / 2, size / 2);
			}
			if (view && !AyuSettings::getInstance().streamerMode()) {
				size = AvatarSize(button->height());
				const auto open = button->menuProgress();
				const auto ring = (*active == button) ? 1. : open;
				const auto pivot = QRectF(button->rect()).center();
				if (ring > 0.) {
					const auto radius = size / 2. + (2. * ring * st::lineWidth);
					p.setBrush(Qt::NoBrush);
					p.setPen(QPen(st::sideBarIconFgActive->c, 2 * st::lineWidth));
					p.setOpacity(ring);
					p.drawEllipse(pivot, radius, radius);
					p.setOpacity(1.);
				}
				p.save();
				if (open > 0.) {
					p.setRenderHint(QPainter::SmoothPixmapTransform);
					p.translate(pivot);
					p.scale(1. - .1 * open, 1. - .1 * open);
					p.translate(-pivot);
				}
				controller->session().user()->paintUserpic(
					p,
					*view,
					(button->width() - size) / 2,
					(button->height() - size) / 2,
					size,
					true);
				p.restore();
			} else {
				const auto selected = (*active == button);
				const auto scale = button->iconScale(animation->value(1.), selected);
				p.save();
				if (scale != 1.) {
					const auto pivot = QRectF(button->rect()).center();
					p.setRenderHint(QPainter::SmoothPixmapTransform);
					p.translate(pivot);
					p.scale(scale, scale);
					p.translate(-pivot);
				}
				glyph->paintInCenter(p, button->rect(), selected
					? st::sideBarIconFgActive->c
					: st::sideBarIconFg->c);
				p.restore();
			}
		});
		button->show();
		return button;
	};
	const auto profile = add(
		tr::lng_menu_my_profile(tr::now),
		st::menuIconProfile,
		[=] {
			controller->showSection(
				Info::Stories::MakeMyProfile(controller->session().user()));
		},
		true);
	SetupAccountsMenu(profile, controller);
	controller->session().downloaderTaskFinished(
	) | rpl::on_next([=] { profile->update(); }, profile->lifetime());
	const auto others = profile->lifetime().make_state<OthersUnreadState>();
	rpl::combine(
		OtherAccountsUnreadState(&controller->session().account()),
		AyuSettings::getInstance().hideNotificationCountersValue(),
		AyuSettings::getInstance().streamerModeValue()
	) | rpl::on_next([=](
			const OthersUnreadState &state,
			bool hidden,
			bool streaming) {
		*others = (hidden || streaming) ? OthersUnreadState() : state;
		profile->update();
	}, profile->lifetime());
	profile->paintOn([=](QPainter &p) {
		if (others->count) {
			const auto size = AvatarSize(profile->height());
			const auto offset = qRound(size / std::sqrt(8.));
			PaintUnreadDot(
				p,
				profile->rect().center() + QPoint(offset, -offset),
				others->allMuted);
		}
	});
	const auto chats = add(
		tr::lng_recent_chats(tr::now),
		st::menuIconChats,
		[=] { controller->content()->setQuickFilter(Filter::All); });
	chats->paintOn([=](QPainter &p) {
		if (!controller->session().data().unreadBadge()
			|| AyuSettings::getInstance().hideNotificationCounters()) {
			return;
		}
		const auto x = (chats->width() + st::menuIconChats.width()) / 2;
		const auto y = (chats->height() - st::menuIconChats.height()) / 2;
		PaintUnreadDot(p, QPoint(x, y), false);
	});
	rpl::merge(
		controller->session().data().unreadBadgeChanges(),
		AyuSettings::getInstance().hideNotificationCountersChanges() | rpl::to_empty
	) | rpl::on_next([=] { chats->update(); }, chats->lifetime());
	const auto folders = add(
		tr::lng_filters_title(tr::now),
		st::menuIconShowInFolder,
		nullptr);
	folders->setSecondaryAction([=] { openFiltersSettings(); });
	add(tr::lng_menu_calls(tr::now), st::menuIconPhone, [=] {
		::Calls::ShowCallsBox(controller);
	});
	const auto channels = add(
		tr::lng_recent_channels(tr::now),
		st::menuIconChannel,
		[=] { controller->content()->setQuickFilter(Filter::Channels); });
	const auto saved = add(
		tr::lng_saved_messages(tr::now),
		st::menuIconSavedMessages,
		[=] {
			controller->showPeerHistory(
				controller->session().user(),
				SectionShow::Way::Forward);
		});
	add(tr::lng_menu_contacts(tr::now), st::menuIconGroups, [=] {
		controller->show(PrepareContactsBox(controller));
	});
	const auto settings = add(
		tr::lng_menu_settings(tr::now),
		st::menuIconSettings,
		[=] { controller->showSettings(); });
	settings->setSecondaryAction([=] {
		controller->widget()->showMainMenu();
	});
	folders->paintOn([=](QPainter &p) {
		const auto t = folders->menuProgress();
		const auto center = QRectF(folders->rect()).center();
		const auto icon = st::menuIconShowInFolder.width();
		const auto chevron = st::fluidaFolderChevron;
		const auto accent = st::sideBarIconFgActive->c;
		const auto fg = (*active == folders)
			? accent
			: anim::color(st::sideBarIconFg->c, accent, t);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(QPen(fg, 1.5 * st::lineWidth, Qt::SolidLine, Qt::RoundCap));
		p.translate(center);
		if (t > 0.) {
			p.setOpacity(t);
			const auto w = icon * .36;
			const auto h = icon * (.2 + .14 * t);
			const auto shift = w * .48 * t;
			auto flap = QPainterPath();
			flap.moveTo(-w, h);
			flap.lineTo(-w + shift, 0.);
			flap.lineTo(w + shift, 0.);
			flap.lineTo(w, h);
			auto fill = accent;
			fill.setAlpha(75);
			p.setBrush(fill);
			p.drawPath(flap);
			p.setOpacity(1.);
		}
		p.translate(icon / 2. + chevron.width() + st::lineWidth, 0.);
		p.rotate(90. * (t - 1.));
		const auto x = chevron.width() / 2.;
		const auto y = chevron.height() / 2.;
		p.drawLine(QPointF(-x, -y), QPointF(0., y));
		p.drawLine(QPointF(0., y), QPointF(x, -y));
	});
	const auto open = [=] {
		if (_foldersMenu) {
			_foldersMenu->hideMenu();
			return;
		}
		showFolders(folders, [=](FilterId id) {
			const auto back = (*active == settings)
				|| (*active == profile)
				|| (*active == saved);
			controller->setActiveChatsFilter(id);
			if (back && !controller->adaptive().isOneColumn()) {
				controller->clearSectionStack();
			}
		});
		if (const auto menu = _foldersMenu.get()) {
			folders->trackMenu(menu);
			menu->animatePhaseValue() | rpl::on_next([=](
					Ui::PopupMenu::AnimatePhase phase) {
				if (phase == Ui::PopupMenu::AnimatePhase::StartHide
					|| phase == Ui::PopupMenu::AnimatePhase::Hidden) {
					_drag.timer.cancel();
					_drag.filterId = FilterId(-1);
				}
			}, menu->lifetime());
		}
	};
	folders->setClickedCallback(open);
	folders->setAcceptDrops(true);
	folders->events() | rpl::on_next([=](not_null<QEvent*> event) {
		if (event->type() != QEvent::DragEnter) {
			return;
		}
		const auto drag = static_cast<QDragEnterEvent*>(event.get());
		const auto data = drag->mimeData();
		if (HistoryFromMimeData(data, &controller->session())
			|| Storage::ComputeMimeDataState(data) != Storage::MimeDataState::None) {
			drag->acceptProposedAction();
			if (!_foldersMenu) {
				open();
			}
		}
	}, folders->lifetime());
	*active = chats;
	_outer.paintOn([=](QPainter &p) {
		PaintFilterBackground(p, &_outer, false);
		p.setCompositionMode(QPainter::CompositionMode_SourceOver);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		auto bg = st::windowBgActive->c;
		bg.setAlpha(30);
		p.setBrush(bg);
		const auto size = std::min(st::fluidaSidebarButton, chats->height());
		if (size <= 0) {
			return;
		}
		const auto current = position();
		const auto distance = std::abs(current.circle - current.marker);
		const auto stretch = 1. + .3 * distance / (distance + size * .2);
		p.drawEllipse(
			QPointF((*active)->geometry().center().x(), current.circle),
			size / (2. * stretch),
			size * stretch / 2.);
		const auto marker = st::fluidaSidebarMarker;
		p.setBrush(st::windowBgActive->c);
		p.drawRoundedRect(
			QRectF(
				0,
				current.marker - marker.height() / 2.,
				marker.width(),
				marker.height()),
			marker.width() / 2.,
			marker.width() / 2.);
	});
	const auto filters = &controller->session().data().chatsFilters();
	const auto showFoldersButton = _outer.lifetime().make_state<
		rpl::variable<bool>>(false);
	rpl::merge(
		Data::AmPremiumValue(&controller->session()) | rpl::to_empty,
		filters->changed(),
		Core::App().settings().chatFiltersHorizontalChanges() | rpl::to_empty
	) | rpl::on_next([=] {
		if (_foldersMenu) {
			_foldersMenu->hideMenu(true);
		}
		if (_popupMenu) {
			_popupMenu->hideMenu(true);
		}
		const auto &list = filters->list();
		const auto horizontal = filters->has()
			&& Core::App().settings().chatFiltersHorizontal();
		*showFoldersButton = !horizontal && (filters->has()
			|| (list.size() == 1 && list.front().id()));
		if (!showFoldersButton->current()
			|| !controller->widget()->sessionContent()) {
			return;
		}
		const auto current = controller->activeChatsFilterCurrent();
		const auto limit = Data::PremiumLimits(&controller->session())
			.dialogFiltersCurrent();
		const auto i = ranges::find(list, current, &Data::ChatFilter::id);
		const auto locked = current
			&& i != end(list)
			&& ranges::count_if(begin(list), i, &Data::ChatFilter::id) >= limit;
		if (locked || (!current && AyuSettings::getInstance().hideAllChatsFolder())) {
			controller->setActiveChatsFilter(filters->defaultId());
		}
	}, _outer.lifetime());
	rpl::combine(
		_parent->heightValue(),
		showFoldersButton->value()
	) | rpl::on_next([=](int height, bool show) {
		folders->setVisible(show);
		const auto width = Platform::IsMac()
			? st::fluidaMacSidebarWidth
			: st::fluidaSidebarWidth;
		const auto skip = st::fluidaSidebarSkip;
		const auto reserved = (Platform::IsMac() && !_parent->window()->isFullScreen())
			? st::fluidaWindowButtonsTop
			: 0;
		const auto count = int(buttons.size()) - (show ? 0 : 1);
		const auto available = std::max(height - 2 * skip - reserved, 0);
		const auto row = std::min(st::fluidaSidebarRow, available / count);
		_outer.setGeometry(0, 0, width, height);
		auto top = reserved + skip;
		for (const auto button : buttons) {
			if (button == folders && !show) {
				continue;
			}
			if (button == settings) {
				top = height - skip - row;
			}
			button->setGeometry(0, top, width, row);
			top += row;
		}
		_outer.update();
	}, _outer.lifetime());
	crl::on_main(&_outer, [=] {
		rpl::combine(
			controller->content()->quickFilterValue(),
			controller->content()->fluidaPageValue(),
			controller->activeChatValue(),
			controller->adaptive().oneColumnValue(),
			overlay->value(),
			controller->activeChatsFilter(),
			showFoldersButton->value()
		) | rpl::on_next([=](
				Filter filter,
				Ayu::Fluida::Page page,
				Dialogs::Key key,
				bool oneColumn,
				NavigationButton *layer,
				FilterId id,
				bool showFolders) {
			const auto peer = key.peer();
			const auto next = layer
				? layer
				: (page == Ayu::Fluida::Page::Profile)
				? profile
				: (page == Ayu::Fluida::Page::Settings)
				? settings
				: (peer && peer->isSelf())
				? (oneColumn ? saved : profile)
				: (filter == Filter::Channels)
				? channels
				: (showFolders && id)
				? folders
				: chats;
			if (next == *active) {
				return;
			}
			*origin = position();
			const auto t = animation->value(1.);
			for (const auto button : buttons) {
				button->captureScale(t, button == *active);
			}
			animation->stop();
			(*active)->update();
			*active = next;
			next->update();
			_outer.update();
			if (anim::Disabled() || PowerSaving::On(PowerSaving::kAnimations)) {
				return;
			}
			animation->start([=] {
				if (PowerSaving::On(PowerSaving::kAnimations)) {
					animation->stop();
				}
				_outer.update();
			}, 0., 1., kNavigationDuration);
		}, _outer.lifetime());
	});
	_outer.show();
}

void FiltersMenu::setupMenuButton() {
	setupMainMenuIcon();
	_menu.setIsMenuButton(true);
	_menu.setAccessibleName(tr::lng_main_menu(tr::now));

	_menu.setAttribute(Qt::WA_OpaquePaintEvent, false);
	_outer.setAttribute(Qt::WA_OpaquePaintEvent);
	_outer.show();

	// Keep the sidebar's Tab chain in visual order: the main menu button
	// above the scroll area, and inside it the folders list (entered at
	// its roving Tab-stop), the favorite link and the edit button - even
	// as folders are reordered and the favorite appears or disappears.
	_outer.setVisualTabOrder(true);
	_outer.paintOn([=](QPainter &p) {
		PaintFilterBackground(p, &_outer, false);
	});

	_parent->heightValue(
	) | rpl::on_next([=](int height) {
		const auto width = st::windowFiltersWidth;
		_outer.setGeometry({ 0, 0, width, height });
		_menu.resizeToWidth(width);
		_menu.move(0, 0);
		_scroll.setGeometry(
			{ 0, _menu.height(), width, height - _menu.height() });
		_container->resizeToWidth(width);
		_container->move(0, 0);
	}, _outer.lifetime());

	_menu.setClickedCallback([=] {
		_session->widget()->showMainMenu();
	});
}

void FiltersMenu::setup() {
	if (_navigation) {
		setupNavigation();
		return;
	}
	setupDragAndDrop();
	_container->setVisualTabOrder(true);
	setupMenuButton();
	auto premium = Data::AmPremiumValue(&_session->session());

	const auto filters = &_session->session().data().chatsFilters();
	rpl::combine(
		rpl::single(rpl::empty) | rpl::then(rpl::merge(
			filters->changed(),
			Core::App().settings().chatFiltersHorizontalChanges() | rpl::to_empty)),
		std::move(premium)
	) | rpl::on_next([=] {
		refresh();
	}, _outer.lifetime());

	_activeFilterId = _session->activeChatsFilterCurrent();
	_session->activeChatsFilter(
	) | rpl::filter([=](FilterId id) {
		return (id != _activeFilterId);
	}) | rpl::on_next([=](FilterId id) {
		if (!_list) {
			_activeFilterId = id;
			return;
		}
		const auto i = _filters.find(_activeFilterId);
		if (i != end(_filters)) {
			i->second->setActive(false);
		}
		_activeFilterId = id;
		const auto j = _filters.find(_activeFilterId);
		if (j != end(_filters)) {
			j->second->setActive(true);
			scrollToButton(j->second);
		}
		_reorder->finishReordering();
	}, _outer.lifetime());

	Core::App().settings().chatFiltersTabsModeValue(
	) | rpl::skip(1) | rpl::on_next([=] {
		if (!_list) {
			return;
		}
		_setup = prepareButton(
			_container,
			-1,
			{ TextWithEntities{ tr::lng_filters_setup(tr::now) } },
			Ui::FilterIcon::Edit);
		if (_favorite) {
			_favorite = nullptr;
			updateFavorite();
		}
		refresh();
	}, _outer.lifetime());
}

void FiltersMenu::setupDragAndDrop() {
	SetupFilterDragAndDrop(
		&_outer,
		&_session->session(),
		[=](QPoint globalPos) -> std::optional<FilterId> {
			if (!_list
				|| _scroll.isHidden()
				|| !_scroll.rect().contains(_scroll.mapFromGlobal(globalPos))) {
				return std::nullopt;
			}
			const auto localPos = _list->mapFromGlobal(globalPos);
			for (const auto &[id, button] : _filters) {
				if (button->geometry().contains(localPos)) {
					return id;
				}
			}
			return std::nullopt;
		},
		[=] { return _activeFilterId; },
		[=](FilterId filterId) {
			for (const auto &[id, button] : _filters) {
				button->setForceRippled(id == filterId);
			}
		});
}

void FiltersMenu::setupMainMenuIcon() {
	OtherAccountsUnreadState(
		&_session->session().account()
	) | rpl::on_next([=](const OthersUnreadState &state) {
		auto icon = !state.count
			? nullptr
			: !state.allMuted
			? &st::windowFiltersMainMenuUnread
			: &st::windowFiltersMainMenuUnreadMuted;

		const auto &settings = AyuSettings::getInstance();
		if (settings.hideNotificationCounters()) {
			icon = nullptr;
		}

		_menu.setIconOverride(icon, icon);
	}, _outer.lifetime());
}

void FiltersMenu::scrollToButton(not_null<Ui::RpWidget*> widget) {
	const auto globalPosition = widget->mapToGlobal(QPoint(0, 0));
	const auto localTop = _scroll.mapFromGlobal(globalPosition).y();
	const auto localBottom = localTop + widget->height() - _scroll.height();
	const auto isTopEdge = (localTop < 0);
	const auto isBottomEdge = (localBottom > 0);
	if (!isTopEdge && !isBottomEdge) {
		return;
	}

	_scrollToAnimation.stop();
	const auto scrollTop = _scroll.scrollTop();
	const auto scrollTo = scrollTop + (isBottomEdge ? localBottom : localTop);

	auto scroll = [=] {
		const auto animated
			= int(base::SafeRound(_scrollToAnimation.value(scrollTo)));
		_scroll.scrollToY(animated);
	};

	_scrollToAnimation.start(
		std::move(scroll),
		scrollTop,
		scrollTo,
		st::slideDuration,
		anim::sineInOut);
}

void FiltersMenu::applyFilterAt(int start, int delta) {
	const auto &list = _session->session().data().chatsFilters().list();
	const auto count = int(list.size());
	// Move focus to the folder at `start`, then in the `delta` direction,
	// stopping at the bounds (no wrap). Arrow keys only move focus; activation
	// (switching the chat list, or opening the Premium box for a locked folder)
	// happens when the user presses Enter on the focused folder.
	for (auto index = start; index >= 0 && index < count; index += delta) {
		const auto i = _filters.find(list[index].id());
		if (i != end(_filters)) {
			const auto raw = i->second.get();
			// Just move focus; the FocusIn handler makes this the list's single
			// Tab-stop (setListTabStop). Arrows only move focus, so - unlike the
			// old activate-on-arrow path - nothing scrolls the focused folder
			// into view; do that explicitly.
			raw->setFocus();
			scrollToButton(raw);
			return;
		}
	}
}

void FiltersMenu::moveToFilter(int delta) {
	const auto &list = _session->session().data().chatsFilters().list();
	const auto count = int(list.size());
	// Move relative to the currently focused folder, so navigation continues
	// from a locked one (which only takes focus, without becoming active); fall
	// back to the active folder when nothing is focused.
	auto current = 0;
	for (auto i = 0; i != count; ++i) {
		const auto it = _filters.find(list[i].id());
		if (it != end(_filters) && it->second->hasFocus()) {
			current = i;
			break;
		} else if (list[i].id() == _activeFilterId) {
			current = i;
		}
	}
	applyFilterAt(current + delta, delta);
}

void FiltersMenu::moveToFilterEdge(int delta) {
	const auto count = int(
		_session->session().data().chatsFilters().list().size());
	applyFilterAt((delta > 0) ? 0 : (count - 1), delta);
}

void FiltersMenu::setListTabStop(not_null<Ui::SideBarButton*> stop) {
	// Single source of truth for the list's roving Tab-stop: promote `stop`
	// to the only TabFocus item and demote the previous one, so Tab always
	// enters the list at the same folder. Its position in the Tab chain
	// comes from the containers' visual order (see setup()).
	if (const auto previous = _tabStop.get(); previous && previous != stop) {
		previous->setFocusPolicy(Qt::ClickFocus);
	}
	stop->setFocusPolicy(Qt::TabFocus);
	_tabStop = stop.get();

	// The Tab-stop moved outside of any layout change, so a Tab entering
	// the sidebar from outside would still walk to the demoted button's
	// old chain position - rewire the visual order right away.
	_outer.refreshVisualTabOrder();
	_container->refreshVisualTabOrder();
}

bool FiltersMenu::listFocused() const {
	for (const auto &[id, button] : _filters) {
		if (button->hasFocus()) {
			return true;
		}
	}
	return false;
}

void FiltersMenu::refresh() {
	// AyuGram hideAllChatsFolder
	const auto &settings = AyuSettings::getInstance();

	const auto filters = &_session->session().data().chatsFilters();
	if (!filters->has() || _ignoreRefresh) {
		return;
	}
	const auto oldTop = _scroll.scrollTop();
	const auto reorderAll = premium();
	if (!_list) {
		setupList();
	}
	_reorder->cancel();

	_reorder->clearPinnedIntervals();
	const auto maxLimit = (reorderAll ? 1 : 0)
		+ Data::PremiumLimits(&_session->session()).dialogFiltersCurrent();
	const auto premiumFrom = (reorderAll ? 0 : 1) + maxLimit;
	if (!reorderAll && !settings.hideAllChatsFolder()) {
		_reorder->addPinnedInterval(0, 1);
	}
	_reorder->addPinnedInterval(
		premiumFrom,
		std::max(1, int(filters->list().size()) - maxLimit));

	// Remember which folder holds keyboard focus so the roving Tab-stop can be
	// re-established on its replacement after the rebuild: the new buttons are
	// constructed while _filters still holds the old ones, so their own seeding
	// can't see the focus and would leave the list with no Tab-stop.
	auto focusedId = std::optional<FilterId>();
	for (const auto &[id, button] : _filters) {
		if (button->hasFocus()) {
			focusedId = id;
			break;
		}
	}

	auto now = base::flat_map<int, base::unique_qptr<Ui::SideBarButton>>();
	const auto &currentFilter = _session->activeChatsFilterCurrent();
	using Mode = Ui::ChatsFiltersTabsMode;
	const auto withIcons = (tabsMode() != Mode::TextOnly);
	_titleIconsLifetime.destroy();
	for (const auto &filter : filters->list()) {
		const auto nextIsLocked = (now.size() >= premiumFrom);
		if (nextIsLocked && (currentFilter == filter.id())) {
			_session->setActiveChatsFilter(FilterId(0));
		}
		const auto title = filter.title();
		const auto titleIcon = (withIcons && filter.id())
			? Ui::ResolveFilterTitleIcon(
				&_session->session(),
				filter,
				title,
				&_outer,
				_titleIconsLifetime,
				[=] { refresh(); })
			: Ui::FilterTitleIcon();
		auto button = prepareButton(
			_list,
			filter.id(),
			title,
			Ui::ComputeFilterIcon(filter),
			nextIsLocked,
			false,
			&titleIcon);
		now.emplace(filter.id(), std::move(button));
	}
	_filters = std::move(now);
	// Re-establish the list's Tab-stop on the folder that was focused (if it
	// survived the rebuild), else on the active one, so a refresh - rename,
	// deletion, Premium-state change - never leaves the list without a Tab-stop.
	auto refocus = (Ui::SideBarButton*)nullptr;
	if (Ui::ScreenReaderModeActive()) {
		auto i = focusedId ? _filters.find(*focusedId) : end(_filters);
		if (i == end(_filters)) {
			i = _filters.find(_activeFilterId);
		}
		if (i != end(_filters)) {
			setListTabStop(i->second.get());
			// setListTabStop only fixes the Tab order; the std::move above
			// destroyed the focused button, so Qt also dropped keyboard focus
			// (to the menu, the edit button or nowhere). If a folder held it,
			// restore focus to the replacement - or the active fallback - below,
			// once the scroll is restored, so it lands focused and visible and a
			// screen reader keeps reading a folder rather than where focus fell.
			if (focusedId) {
				refocus = i->second.get();
			}
		}
	}
	_reorder->start();

	_container->resizeToWidth(_outer.width());

	// After the filters are refreshed, the scroll is reset,
	// so we have to restore it.
	_scroll.scrollToY(oldTop);

	if (settings.hideAllChatsFolder()
		&& _session->widget()->sessionContent()) {
		_session->setActiveChatsFilter(filters->lookupId(0));
	}

	if (refocus) {
		refocus->setFocus();
		scrollToButton(refocus);
	}
}

void FiltersMenu::setupList() {
	_list = _container->add(object_ptr<TabListLayout>(_container));
	_list->setAccessibleName(tr::lng_filters_title(tr::now));
	_setup = prepareButton(
		_container,
		-1,
		{ TextWithEntities{ tr::lng_filters_setup(tr::now) } },
		Ui::FilterIcon::Edit);
	_reorder = std::make_unique<Ui::VerticalLayoutReorder>(_list, &_scroll);

	_reorder->updates(
	) | rpl::on_next([=](Ui::VerticalLayoutReorder::Single data) {
		using State = Ui::VerticalLayoutReorder::State;
		if (data.state == State::Started) {
			++_reordering;
		} else {
			Ui::PostponeCall(&_outer, [=] {
				--_reordering;
			});
			if (data.state == State::Applied) {
				applyReorder(data.widget, data.oldPosition, data.newPosition);
			}
		}
	}, _outer.lifetime());

	base::options::lookup<QString>(kOptionFolderFavoriteLink).changes(
	) | rpl::on_next([=] {
		updateFavorite();
	}, _outer.lifetime());
	updateFavorite();
}

void FiltersMenu::updateFavorite() {
	const auto link = base::options::lookup<QString>(
		kOptionFolderFavoriteLink).value().trimmed();
	if (link.isEmpty()) {
		if (_favorite && _favorite->toggled()) {
			// Animate out; the finished callback drops it afterwards.
			_favorite->toggle(false, anim::type::normal);
		} else if (_favorite) {
			// Hidden already (e.g. still resolving), so nothing to animate.
			destroyFavorite();
		}
		return;
	}
	if (!_favorite) {
		createFavorite();
	}
	const auto button = _favorite->entity();
	button->setLink(link);
	if (button->shown() && !_favorite->toggled()) {
		_favorite->toggle(true, anim::type::normal);
	}
}

void FiltersMenu::createFavorite() {
	_favorite = base::unique_qptr<Ui::SlideWrap<FolderFavoriteButton>>(
		_container->insert(
			_container->count() - 1,
			object_ptr<Ui::SlideWrap<FolderFavoriteButton>>(
				_container,
				object_ptr<FolderFavoriteButton>(
					_container,
					_session,
					buttonStyle()))));
	_favorite->entity()->setAttribute(Qt::WA_OpaquePaintEvent, false);
	_favorite->toggle(false, anim::type::instant);
	_favorite->setFinishedCallback([=] {
		if (_favorite && !_favorite->toggled()) {
			destroyFavorite();
		}
	});
	_favorite->entity()->shownValue(
	) | rpl::on_next([=](bool shown) {
		if (_favorite && shown) {
			_favorite->toggle(true, anim::type::normal);
		}
	}, _favorite->lifetime());
}

void FiltersMenu::destroyFavorite() {
	Ui::PostponeCall(&_outer, [=] {
		const auto empty = base::options::lookup<QString>(
			kOptionFolderFavoriteLink).value().trimmed().isEmpty();
		if (_favorite && !_favorite->toggled() && empty) {
			_favorite = nullptr;
		}
	});
}

bool FiltersMenu::premium() const {
	return _session->session().user()->isPremium();
}

Ui::ChatsFiltersTabsMode FiltersMenu::tabsMode() const {
	return Ui::VerticalChatsFiltersTabsMode(
		Core::App().settings().chatFiltersTabsMode());
}

const style::SideBarButton &FiltersMenu::buttonStyle() const {
	using Mode = Ui::ChatsFiltersTabsMode;
	switch (tabsMode()) {
	case Mode::TextOnly: return st::windowFiltersButtonTextOnly;
	case Mode::TextAndIcons: return st::windowFiltersButton;
	case Mode::IconsOnly: return st::windowFiltersButtonIconsOnly;
	}
	return st::windowFiltersButton;
}

base::unique_qptr<Ui::SideBarButton> FiltersMenu::prepareButton(
		not_null<Ui::VerticalLayout*> container,
		FilterId id,
		Data::ChatFilterTitle title,
		Ui::FilterIcon icon,
		bool locked,
		bool toBeginning,
		const Ui::FilterTitleIcon *titleIcon) {
	const auto isStatic = title.isStatic;
	const auto paused = [=] {
		return On(PowerSaving::kEmojiChat)
			|| _session->isGifPausedAtLeastFor(Window::GifPauseReason::Any);
	};
	// A real folder (id >= 0), locked or not, is a selectable list item; only
	// the "Edit" button (id < 0) stays a plain button. Establish this before
	// inserting the widget - insertion shows the child immediately, so
	// configuring the role up front avoids a transient or separately-announced
	// role change.
	const auto listItem = (id >= 0);
	const auto mode = tabsMode();
	const auto lockedText = locked
		&& (mode != Ui::ChatsFiltersTabsMode::IconsOnly);
	const auto &style = !lockedText
		? buttonStyle()
		: (mode == Ui::ChatsFiltersTabsMode::TextOnly)
		? st::windowFiltersButtonTextOnlyLocked
		: st::windowFiltersButtonLocked;
	auto prepared = object_ptr<Ui::SideBarButton>(
		container,
		!id
			? tr::marked(tr::lng_filters_all(tr::now))
			: titleIcon
			? Ui::FilterTitleWithoutIcon(title.text, *titleIcon)
			: title.text,
		style,
		Core::TextContext({
			.session = &_session->session(),
			.customEmojiLoopLimit = isStatic ? -1 : 0,
		}),
		paused);
	prepared->setLocked(locked);
	prepared->setIsListItem(listItem);
	prepared->setShowIcon(mode != Ui::ChatsFiltersTabsMode::TextOnly);
	prepared->setShowText(mode != Ui::ChatsFiltersTabsMode::IconsOnly);
	auto added = toBeginning
		? container->insert(0, std::move(prepared))
		: container->add(std::move(prepared));
	auto button = base::unique_qptr<Ui::SideBarButton>(std::move(added));
	const auto raw = button.get();
	if (!lockedText) {
		raw->paintOn([=](QPainter &p) {
			const auto active = (_session->activeChatsFilterCurrent() == id);
			PaintFilterBackground(p, raw, active);
		});
	}
	const auto nameText = id
		? title.text.text
		: tr::lng_filters_all(tr::now);
	const auto &icons = Ui::LookupFilterIcon(id
		? icon
		: Ui::FilterIcon::All);
	raw->setIconOverride(icons.normal, icons.active);
	if (titleIcon && titleIcon->document) {
		raw->setIconPainter(
			Ui::MakeFilterEmojiIcon(
				raw,
				*titleIcon,
				isStatic,
				paused));
	}
	if (id >= 0) {
		if (locked) {
			// Surface a locked folder's premium-gated status and what pressing
			// it does, which the visual lock glyph alone can't convey to a
			// screen reader.
			raw->setAccessibleName(
				tr::lng_sr_folder_locked(tr::now, lt_text, nameText));
			raw->setAccessibleDescription(
				tr::lng_sr_folder_locked_about(tr::now));
		}
		SetupFolderBadge(
			raw,
			&_session->session(),
			id,
			nameText,
			locked);
	}
	if (listItem) {
		// The list has one roving Tab-stop and it follows keyboard focus (the
		// FocusIn handler below makes the focused folder the single Tab-stop via
		// setListTabStop). Here we only track screen-reader mode - which toggles
		// whether the items are focusable at all - and seed the Tab-stop on the
		// active folder, so Tab reaches the list there while nothing is focused.
		rpl::combine(
			Ui::ScreenReaderModeActiveValue(),
			rpl::single(
				_session->activeChatsFilterCurrent()
			) | rpl::then(
				_session->activeChatsFilter()
			) | rpl::map([=](FilterId active) {
				return (active == id);
			}) | rpl::distinct_until_changed()
		) | rpl::on_next([=](bool screenReaderActive, bool selected) {
			if (!screenReaderActive) {
				raw->setFocusPolicy(Qt::NoFocus);
			} else if (selected && !listFocused()) {
				setListTabStop(raw);
			} else if (raw->focusPolicy() == Qt::NoFocus) {
				raw->setFocusPolicy(Qt::ClickFocus);
			}
		}, raw->lifetime());
		// Up/Down move focus to the previous/next folder, Home/End to the
		// first/last one (the items are only focusable in screen-reader mode, so
		// this is scoped to it). Activation - switching the chat list, or opening
		// the Premium box for a locked folder - happens on Enter. Focusing an
		// item (by arrow, mouse or UIA SetFocus) makes it the list's Tab-stop.
		base::install_event_filter(raw, [=](not_null<QEvent*> event) {
			if (event->type() == QEvent::FocusIn) {
				setListTabStop(raw);
				return base::EventFilterResult::Continue;
			} else if (event->type() != QEvent::KeyPress) {
				return base::EventFilterResult::Continue;
			}
			switch (static_cast<QKeyEvent*>(event.get())->key()) {
			case Qt::Key_Up: moveToFilter(-1); break;
			case Qt::Key_Down: moveToFilter(1); break;
			case Qt::Key_Home: moveToFilterEdge(1); break;
			case Qt::Key_End: moveToFilterEdge(-1); break;
			default: return base::EventFilterResult::Continue;
			}
			return base::EventFilterResult::Cancel;
		});
	}
	raw->setActive(_session->activeChatsFilterCurrent() == id);
	raw->setClickedCallback([=] {
		if (_reordering) {
			return;
		} else if (raw->locked()) {
			_session->show(Box(
				FiltersLimitBox,
				&_session->session(),
				std::nullopt));
		} else if (id >= 0) {
			_session->setActiveChatsFilter(id);
		} else {
			openFiltersSettings();
		}
	});
	if (id >= 0 && !locked) {
		setupFilterEvents(raw, id);
	}
	return button;
}

void FiltersMenu::setupFilterEvents(
		not_null<Ui::RpWidget*> raw,
		FilterId id) {
	raw->setAcceptDrops(true);
	raw->events(
	) | rpl::filter([=](not_null<QEvent*> e) {
		return e->type() == QEvent::ContextMenu
			|| e->type() == QEvent::DragEnter
			|| e->type() == QEvent::DragMove
			|| e->type() == QEvent::Drop
			|| e->type() == QEvent::DragLeave;
	}) | rpl::on_next([=](not_null<QEvent*> e) {
		if (e->type() == QEvent::ContextMenu) {
			if (_foldersMenu) {
				_foldersMenu->hideMenu(true);
			}
			showMenu(QCursor::pos(), id);
		} else if (e->type() == QEvent::DragEnter) {
			using namespace Storage;
			const auto d = static_cast<QDragEnterEvent*>(e.get());
			const auto data = d->mimeData();
			if (ComputeMimeDataState(data) != MimeDataState::None) {
				_drag.timer.callOnce(ChoosePeerByDragTimeout);
				_drag.filterId = id;
				d->setDropAction(Qt::CopyAction);
				d->accept();
			}
		} else if (e->type() == QEvent::DragMove) {
			_drag.timer.callOnce(ChoosePeerByDragTimeout);
		} else if (e->type() == QEvent::DragLeave || e->type() == QEvent::Drop) {
			_drag.filterId = FilterId(-1);
			_drag.timer.cancel();
		}
	}, raw->lifetime());
}

void FiltersMenu::showFolders(
		not_null<Ui::RpWidget*> button,
		Fn<void(FilterId)> chosen) {
	const auto session = &_session->session();
	const auto &list = session->data().chatsFilters().list();
	const auto current = _session->activeChatsFilterCurrent();
	const auto limit = Data::PremiumLimits(session).dialogFiltersCurrent();
	_foldersMenu = base::make_unique_q<Ui::PopupMenu>(
		button,
		st::fluidaFolderPopup);
	const auto popup = _foldersMenu.get();
	const auto menu = popup->menu();
	auto rows = base::flat_map<FilterId, Ui::Menu::ItemBase*>();
	auto custom = 0;
	for (const auto &filter : list) {
		const auto id = filter.id();
		const auto locked = id && (++custom > limit);
		auto item = base::make_unique_q<FolderAction>(
			menu,
			session,
			filter,
			id == current,
			locked,
			crl::guard(&_outer, [=] {
				if (locked) {
					_session->show(Box(FiltersLimitBox, session, std::nullopt));
				} else {
					chosen(id);
				}
			}));
		const auto raw = item.get();
		if (!locked) {
			setupFilterEvents(raw, id);
			rows.emplace(id, raw);
			base::install_event_filter(raw, [=](not_null<QEvent*> event) {
				if (event->type() == QEvent::MouseButtonRelease
					&& static_cast<QMouseEvent*>(event.get())->button()
						== Qt::RightButton) {
					return base::EventFilterResult::Cancel;
				}
				return base::EventFilterResult::Continue;
			});
		}
		popup->addAction(std::move(item));
	}
	SetupFilterDragAndDrop(
		menu,
		session,
		[=](QPoint global) -> std::optional<FilterId> {
			const auto point = menu->mapFromGlobal(global);
			for (const auto &[id, row] : rows) {
				if (row->geometry().contains(point)) {
					return id;
				}
			}
			return std::nullopt;
		},
		[=] { return _session->activeChatsFilterCurrent(); },
		[=](FilterId selected) {
			for (const auto &[id, row] : rows) {
				row->setSelected(id == selected);
			}
		});
	popup->addSeparator();
	popup->addAction(
		tr::lng_filters_setup_menu(tr::now),
		crl::guard(&_outer, [=] { openFiltersSettings(); }),
		&st::menuIconEdit);
	PopupAtButton(popup, button);
}

void FiltersMenu::openFiltersSettings() {
	const auto filters = &_session->session().data().chatsFilters();
	if (_navigation || filters->suggestedLoaded()) {
		_session->showSettings(Settings::FoldersId());
	} else if (!_waitingSuggested) {
		_waitingSuggested = true;
		filters->requestSuggested();
		filters->suggestedUpdated(
		) | rpl::take(1) | rpl::on_next([=] {
			_session->showSettings(Settings::FoldersId());
		}, _outer.lifetime());
	}
}

void FiltersMenu::showMenu(QPoint position, FilterId id) {
	if (_popupMenu) {
		_popupMenu = nullptr;
		return;
	}
	const auto i = _filters.find(id);
	if (!_navigation && i == end(_filters)) {
		return;
	}
	_popupMenu = base::make_unique_q<Ui::PopupMenu>(
		_navigation ? &_outer : i->second.get(),
		st::popupMenuWithIcons);
	const auto addAction = Ui::Menu::CreateAddActionCallback(_popupMenu);
	const auto data = &_session->session().data();
	if (id) {
		addAction(
			tr::lng_filters_context_edit(tr::now),
			crl::guard(&_outer, [=] { EditExistingFilter(_session, id); }),
			&st::menuIconEdit);

		auto filteredChats = [=] {
			return data->chatsFilters().chatsList(id);
		};
		MarkAsReadMenu::AddChatListAction(
			_session,
			MarkAsReadMenu::ChatListKind::Folder,
			std::move(filteredChats),
			addAction);

		addAction({
			.text = tr::lng_filters_context_remove(tr::now),
			.handler = crl::guard(&_outer, [=, this] {
				_removeApi.request(base::make_weak(&_outer), _session, id);
			}),
			.icon = &st::menuIconDeleteAttention,
			.isAttention = true,
		});
	} else {
		addAction(
			tr::lng_filters_setup_menu(tr::now),
			crl::guard(&_outer, [=] { openFiltersSettings(); }),
			&st::menuIconEdit);

		MarkAsReadMenu::AddChatListAction(
			_session,
			MarkAsReadMenu::ChatListKind::AllChats,
			[=] { return data->chatsList(); },
			addAction);
	}
	if (_popupMenu->empty()) {
		_popupMenu = nullptr;
		return;
	}
	_popupMenu->popup(position);
}

void FiltersMenu::applyReorder(
		not_null<Ui::RpWidget*> widget,
		int oldPosition,
		int newPosition) {
	if (newPosition == oldPosition) {
		return;
	}

	// AyuGram hideAllChatsFolder
	const auto &settings = AyuSettings::getInstance();

	const auto filters = &_session->session().data().chatsFilters();
	const auto &list = filters->list();
	if (!settings.hideAllChatsFolder() && !premium()) {
		if (list[0].id() != FilterId()) {
			filters->moveAllToFront();
		}
	}
	Assert(oldPosition >= 0 && oldPosition < list.size());
	Assert(newPosition >= 0 && newPosition < list.size());
	const auto id = list[oldPosition].id();
	const auto i = _filters.find(id);
	Assert(i != end(_filters));
	Assert(i->second == widget);

	auto order = ranges::views::all(
		list
	) | ranges::views::transform(
		&Data::ChatFilter::id
	) | ranges::to_vector;
	base::reorder(order, oldPosition, newPosition);

	_ignoreRefresh = true;
	filters->saveOrder(order);
	_ignoreRefresh = false;
}

} // namespace Window
