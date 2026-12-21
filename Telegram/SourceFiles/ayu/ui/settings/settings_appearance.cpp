// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_appearance.h"

#include "lang_auto.h"
#include "api/api_news_feed.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/ui/fluida.h"
#include "ayu/ui/fluida_updater.h"
#include "ayu/ui/settings/fluida_picker.h"
#include "lang/lang_instance.h"
#include "ayu/ui/liquid_glass.h"
#include "ayu/ui/boxes/font_selector.h"
#include "ayu/ui/components/avatar_corners_preview.h"
#include "ayu/ui/components/icon_picker.h"
#include "ayu/ui/settings/ayu_builder.h"
#include "ayu/ui/settings/settings_ayu_utils.h"
#include "ayu/ui/settings/settings_main.h"
#include "ayu/ayu_settings.h"
#include "ayu/ayu_ui_settings.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/version.h"
#include "inline_bots/bot_attach_web_view.h"
#include "main/main_app_config.h"
#include "main/main_session.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_ayu_styles.h"
#include "styles/style_dialogs.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_wallet.h"

namespace Settings {

using namespace Builder;
using namespace AyuBuilder;

namespace {

bool HasDrawerBots(not_null<Window::SessionController*> controller) {
	// todo: maybe iterate through all accounts
	const auto bots = &controller->session().attachWebView();
	for (const auto &bot : bots->attachBots()) {
		if (!bot.inMainMenu || !bot.media) {
			continue;
		}
		return true;
	}
	return false;
}

void BuildFluida(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.add([](const WidgetContext &ctx) {
		auto widget = object_ptr<Ui::RpWidget>(ctx.container);
		SetupFluidaPicker(widget.data(), &ctx.controller->window());
		return SectionBuilder::WidgetToAdd{
			.widget = std::move(widget),
			.margin = st::settingsButtonNoIcon.padding,
		};
	}, [] {
		return SearchEntry{
			.id = u"ayu/fluida"_q,
			.title = u"Fluida"_q,
			.keywords = { u"Mono"_q, u"Liquid Glass"_q, u"Doodles"_q },
		};
	});
	builder.addSubsectionTitle(tr::lng_fluida_channel_reading());
	ayu.addToggle({
		.id = u"ayu/fluidaPostPaging"_q,
		.title = tr::lng_fluida_post_paging(),
		.getter = [] { return Ayu::Fluida::PostPagingEnabled(); },
		.setter = [](bool enabled) { Ayu::Fluida::SetPostPagingEnabled(enabled); },
	});
	ayu.addToggle({
		.id = u"ayu/fluidaPullChannel"_q,
		.title = tr::lng_settings_pull_to_next_channel(),
		.getter = [] { return Core::App().settings().pullToNextChannel(); },
		.setter = [](bool enabled) {
			Core::App().settings().setPullToNextChannel(enabled);
			Core::App().saveSettingsDelayed();
		},
	});
	builder.addSkip();
	ayu.addToggle({
		.id = u"ayu/fluidaSendSound"_q,
		.title = tr::lng_fluida_sent_sound(),
		.getter = [] {
			return Core::App().settings().readPref<bool>(
				"fluida-send-sound"_cs,
				false);
		},
		.setter = [](bool enabled) {
			Core::App().settings().writePref<bool>(
				"fluida-send-sound"_cs,
				enabled);
		},
	});
	ayu.addToggle({
		.id = u"ayu/fluidaProfileCard"_q,
		.title = tr::lng_fluida_profile_card(),
		.getter = [] { return Ayu::Fluida::ProfileCardEnabled(); },
		.setter = [](bool enabled) { Ayu::Fluida::SetProfileCardEnabled(enabled); },
	});
	ayu.addToggle({
		.id = u"ayu/fluidaProfileBadge"_q,
		.title = tr::lng_fluida_badge_toggle(),
		.getter = [] { return Ayu::Fluida::ProfileBadgeEnabled(); },
		.setter = [](bool enabled) { Ayu::Fluida::SetProfileBadgeEnabled(enabled); },
		.shown = rpl::single(rpl::empty) | rpl::then(
			Ayu::Fluida::ProfileChanges()
		) | rpl::map([] { return Ayu::Fluida::ProfileCardEnabled(); }),
	});
	builder.addDividerText(tr::lng_fluida_badge_about());
	builder.addSkip();
	const auto ru = Lang::GetInstance().id().startsWith(u"ru"_q);
	const auto controller = builder.controller();
	ayu.addToggle({
		.id = u"ayu/fluidaMemorySaver"_q,
		.title = rpl::single(ru ? u"Экономия памяти"_q : u"Memory Saver"_q),
		.getter = [] { return Ayu::Fluida::MemorySaverEnabled(); },
		.setter = [](bool enabled) {
			Ayu::Fluida::SetMemorySaverEnabled(enabled);
		},
	});
	builder.addButton({
		.id = u"ayu/fluidaTrimMemory"_q,
		.title = rpl::single(ru
			? u"Очистить память сейчас"_q
			: u"Free Memory Now"_q),
		.st = &st::settingsButtonNoIcon,
		.onClick = [=] {
			Ayu::Fluida::TrimMemoryNow();
			controller->showToast(ru
				? u"Кэши и неактивные чаты выгружены"_q
				: u"Caches and idle chats unloaded"_q);
		},
	});
	builder.addButton({
		.id = u"ayu/fluidaCheckUpdates"_q,
		.title = rpl::single(ru
			? u"Проверить обновления Fluida"_q
			: u"Check for Fluida Updates"_q),
		.st = &st::settingsButtonNoIcon,
		.onClick = [=] {
			Ayu::Fluida::CheckForUpdates(controller, true);
		},
	});
	builder.addSkip();
}

void BuildAppIcon(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle({
		.id = u"ayu/appIcon"_q,
		.title = tr::ayu_AppIconHeader(),
	});

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<IconPicker>(ctx.container),
			.margin = st::settingsButtonNoIcon.padding,
		};
	});

#if defined Q_OS_WIN || defined Q_OS_MAC
	builder.addDivider();
	builder.addSkip();
	ayu.addSettingToggle({
		.id = u"ayu/hideNotificationBadge"_q,
		.title = tr::ayu_HideNotificationBadge(),
		.getter = &AyuSettings::hideNotificationBadge,
		.setter = &AyuSettings::setHideNotificationBadge,
	});
	builder.addSkip();
	builder.addDividerText(tr::ayu_HideNotificationBadgeDescription());
	builder.addSkip();
#else // Q_OS_WIN || Q_OS_MAC
	builder.addDivider();
	builder.addSkip();
#endif // Q_OS_WIN || Q_OS_MAC
}

void BuildAvatarCorners(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();
	const auto controller = builder.controller();

	const auto mapRadius = [](int val) {
		if (val == 0) {
			return tr::ayu_AvatarCornersSquare(tr::now).toUpper();
		} else if (val == AyuUiSettings::kMaxAvatarCorners) {
			return tr::ayu_AvatarCornersCircle(tr::now).toUpper();
		}
		return QString::number(val);
	};

	builder.add([=](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		const auto container = ctx.container;
		auto title = object_ptr<Ui::FlatLabel>(
			container,
			tr::ayu_AvatarCorners(),
			st::defaultSubsectionTitle);
		const auto titleRaw = title.data();

		const auto badge = Ui::CreateChild<Ui::PaddingWrap<Ui::FlatLabel>>(
			container,
			object_ptr<Ui::FlatLabel>(
				container,
				settings->avatarCornersValue() | rpl::map(mapRadius),
				st::settingsPremiumNewBadge),
			st::ayuBetaBadgePadding);
		badge->show();
		badge->setAttribute(Qt::WA_TransparentForMouseEvents);
		badge->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(badge);
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgActive);
			const auto r = st::ayuBetaBadgePadding.left();
			p.drawRoundedRect(badge->rect(), r, r);
		}, badge->lifetime());

		titleRaw->geometryValue() | rpl::on_next([=](QRect geometry) {
			badge->moveToLeft(
				geometry.x()
					+ titleRaw->textMaxWidth()
					+ st::settingsPremiumNewBadgePosition.x(),
				geometry.y()
					+ (geometry.height() - badge->height()) / 2);
		}, badge->lifetime());

		return {
			.widget = std::move(title),
			.margin = st::defaultSubsectionTitlePadding,
		};
	}, [] {
		return SearchEntry{
			.id = u"ayu/avatarCorners"_q,
			.title = tr::ayu_AvatarCorners(tr::now),
		};
	});

	auto previewRaw = static_cast<AvatarCornersPreview*>(nullptr);
	builder.add([&](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto preview = object_ptr<AvatarCornersPreview>(
			ctx.container,
			controller);
		previewRaw = preview.data();
		const auto vMargin = st::settingsButtonNoIcon.padding
			- st::defaultDialogRow.padding;
		return {
			.widget = std::move(preview),
			.margin = QMargins(0, vMargin.top(), 0, vMargin.bottom()),
		};
	});

	ayu.addSlider({
		.id = u"ayu/avatarCornersSlider"_q,
		.title = rpl::single(QString()),
		.showTitle = false,
		.steps = AyuUiSettings::kMaxAvatarCorners + 1,
		.current = settings->avatarCorners(),
		.onChanged = [=](int val) {
			AyuSettings::getInstance().setAvatarCorners(val);
			if (previewRaw) {
				previewRaw->update();
			}
		},
		.onFinalChanged = [=](int val) {
			AyuSettings::getInstance().setAvatarCorners(val);
			ShowRestartPrompt(controller);
		},
	});

	ayu.addSettingToggle({
		.id = u"ayu/singleCornerRadius"_q,
		.title = tr::ayu_SingleCornerRadius(),
		.getter = &AyuSettings::singleCornerRadius,
		.setter = &AyuSettings::setSingleCornerRadius,
	});

	builder.addSkip();
	builder.addDividerText(tr::ayu_SingleCornerRadiusDescription());
	builder.addSkip();
}

#if defined Q_OS_WIN || defined Q_OS_MAC
void BuildLiquidGlass(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();
	if (const auto toggle = builder.addButton({
			.id = u"ayu/liquidGlass"_q,
			.title = tr::lng_fluida_glass_panels(),
			.st = &st::settingsButtonNoIcon,
			.toggled = settings->liquidGlassValue(),
		})) {
		toggle->toggledValue() | rpl::on_next([=](bool enabled) {
			settings->setLiquidGlass(enabled);
		}, toggle->lifetime());
	}
	builder.scope([&] {
		auto sample = static_cast<Ayu::GlassStyle*>(nullptr);
		const auto current = Ayu::CurrentGlassStyle();
		const auto preview = builder.add([&](const WidgetContext &ctx) {
			const auto controller = ctx.controller;
			auto widget = object_ptr<Ui::RpWidget>(ctx.container);
			const auto raw = widget.data();
			raw->setFixedHeight(st::defaultDialogRow.height);
			sample = raw->lifetime().make_state<Ayu::GlassStyle>(current);
			raw->paintOn([=](QPainter &p) {
				Ayu::PaintGlassBar(
					p,
					controller,
					raw->rect(),
					QPoint(),
					st::windowBg->c,
					nullptr,
					sample);
				const auto name = AppDisplayName.utf16();
				const auto size = st::glassPreviewIcon;
				const auto gap = st::glassPreviewGap;
				const auto width = st::semiboldFont->width(name);
				const auto x = (raw->width() - width - gap - size) / 2;
				const auto y = (raw->height() - size) / 2;
				p.setRenderHint(QPainter::SmoothPixmapTransform);
				p.drawImage(QRect(x, y, size, size), AyuAssets::currentAppLogo());
				p.setFont(st::semiboldFont);
				p.setPen(st::windowFg);
				p.drawText(
					QRect(x + size + gap, y, width, size),
					Qt::AlignCenter,
					name);
			});
			return SectionBuilder::WidgetToAdd{ .widget = std::move(widget) };
		});
		const auto add = [&](
				QString id,
				rpl::producer<QString> title,
				int Ayu::GlassStyle::*field,
				void (AyuSettings::*setter)(int)) {
			const auto update = [=](int value) {
				sample->*field = value;
				preview->update();
			};
			ayu.addSlider({
				.id = std::move(id),
				.title = std::move(title),
				.steps = 101,
				.current = current.*field,
				.onChanged = update,
				.onFinalChanged = [=](int value) {
					update(value);
					(settings->*setter)(value);
				},
				.formatLabel = [](int value) {
					return QString::number(value) + u'%';
				},
			});
		};
		add(u"ayu/glassTransparency"_q,
			tr::ayu_GlassTransparency(),
			&Ayu::GlassStyle::transparency,
			&AyuSettings::setGlassTransparency);
		add(u"ayu/glassBlur"_q,
			tr::ayu_GlassBlur(),
			&Ayu::GlassStyle::blur,
			&AyuSettings::setGlassBlur);
		add(u"ayu/glassRoundness"_q,
			tr::ayu_GlassRoundness(),
			&Ayu::GlassStyle::roundness,
			&AyuSettings::setGlassRoundness);
		add(u"ayu/glassSpacing"_q,
			tr::ayu_GlassSpacing(),
			&Ayu::GlassStyle::spacing,
			&AyuSettings::setGlassSpacing);
		add(u"ayu/glassHighlights"_q,
			tr::ayu_GlassHighlights(),
			&Ayu::GlassStyle::highlights,
			&AyuSettings::setGlassHighlights);
	}, settings->liquidGlassValue());
}
#endif // Q_OS_WIN || Q_OS_MAC

void BuildAppearance(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();

	builder.addSubsectionTitle(tr::ayu_CategoryAppearance());

	ayu.addSettingToggle({
		.id = u"ayu/materialSwitches"_q,
		.altIds = { u"ayu/newSwitchStyle"_q },
		.title = tr::ayu_MaterialSwitches(),
		.getter = &AyuSettings::materialSwitches,
		.setter = &AyuSettings::setMaterialSwitches,
	});
	ayu.addSettingToggle({
		.id = u"ayu/disableCustomBackgrounds"_q,
		.altIds = { u"ayu/customThemes"_q },
		.title = tr::ayu_DisableCustomBackgrounds(),
		.getter = &AyuSettings::disableCustomBackgrounds,
		.setter = &AyuSettings::setDisableCustomBackgrounds,
	});
	ayu.addSettingToggle({
		.id = u"ayu/hidePremiumStatuses"_q,
		.title = tr::ayu_HidePremiumStatuses(),
		.getter = &AyuSettings::hidePremiumStatuses,
		.setter = &AyuSettings::setHidePremiumStatuses,
	});

	const auto controller = builder.controller();
	builder.addButton({
		.id = u"ayu/monoFont"_q,
		.title = tr::ayu_MonospaceFont(),
		.st = &st::settingsButtonNoIcon,
		.label = rpl::combine(
			settings->monoFontValue(),
			tr::ayu_FontDefault()
		) | rpl::map([](const QString &font, const QString &fallback) {
			return font.isEmpty() ? fallback : font;
		}),
		.onClick = [=] {
			AyuUi::FontSelectorBox::Show(
				controller,
				[=](const QString &font) {
					AyuSettings::getInstance().setMonoFont(font);
				});
		},
	});

	ayu.addSectionDivider();
}

void BuildChatFolders(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_ChatFoldersHeader());

	ayu.addSettingToggle({
		.id = u"ayu/hideNotificationCounters"_q,
		.altIds = { u"ayu/tabCounter"_q },
		.title = tr::ayu_HideNotificationCounters(),
		.getter = &AyuSettings::hideNotificationCounters,
		.setter = &AyuSettings::setHideNotificationCounters,
	});
	ayu.addSettingToggle({
		.id = u"ayu/hideAllChatsFolder"_q,
		.altIds = { u"ayu/hideAllChats"_q },
		.title = tr::ayu_HideAllChats(),
		.getter = &AyuSettings::hideAllChatsFolder,
		.setter = &AyuSettings::setHideAllChatsFolder,
	});

	ayu.addSectionDivider();
}

void BuildTrayElements(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_TrayElementsHeader());

	ayu.addSettingToggle({
		.id = u"ayu/showGhostToggleInTray"_q,
		.title = tr::ayu_EnableGhostModeTray(),
		.getter = &AyuSettings::showGhostToggleInTray,
		.setter = &AyuSettings::setShowGhostToggleInTray,
	});

#if defined Q_OS_WIN || defined Q_OS_MAC
	ayu.addSettingToggle({
		.id = u"ayu/showStreamerToggleInTray"_q,
		.title = tr::ayu_EnableStreamerModeTray(),
		.getter = &AyuSettings::showStreamerToggleInTray,
		.setter = &AyuSettings::setShowStreamerToggleInTray,
	});
#endif // Q_OS_WIN || Q_OS_MAC

	ayu.addSectionDivider();
}

void BuildDrawerElements(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_DrawerElementsHeader());

	ayu.addSettingToggle({
		.id = u"ayu/showMyProfileInDrawer"_q,
		.title = tr::lng_menu_my_profile(),
		.getter = &AyuSettings::showMyProfileInDrawer,
		.setter = &AyuSettings::setShowMyProfileInDrawer,
		.icon = { &st::menuIconProfile },
	});

	const auto controller = builder.controller();
	if (controller && HasDrawerBots(controller)) {
		ayu.addSettingToggle({
			.id = u"ayu/showBotsInDrawer"_q,
			.title = tr::lng_filters_type_bots(),
			.getter = &AyuSettings::showBotsInDrawer,
			.setter = &AyuSettings::setShowBotsInDrawer,
			.icon = { &st::menuIconBot },
		});
	}

	ayu.addSettingToggle({
		.id = u"ayu/showNewGroupInDrawer"_q,
		.title = tr::lng_create_group_title(),
		.getter = &AyuSettings::showNewGroupInDrawer,
		.setter = &AyuSettings::setShowNewGroupInDrawer,
		.icon = { &st::menuIconGroups },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showNewChannelInDrawer"_q,
		.title = tr::lng_create_channel_title(),
		.getter = &AyuSettings::showNewChannelInDrawer,
		.setter = &AyuSettings::setShowNewChannelInDrawer,
		.icon = { &st::menuIconChannel },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showContactsInDrawer"_q,
		.title = tr::lng_menu_contacts(),
		.getter = &AyuSettings::showContactsInDrawer,
		.setter = &AyuSettings::setShowContactsInDrawer,
		.icon = { &st::menuIconUserShow },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showCallsInDrawer"_q,
		.title = tr::lng_menu_calls(),
		.getter = &AyuSettings::showCallsInDrawer,
		.setter = &AyuSettings::setShowCallsInDrawer,
		.icon = { &st::menuIconPhone },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showSavedMessagesInDrawer"_q,
		.title = tr::lng_saved_messages(),
		.getter = &AyuSettings::showSavedMessagesInDrawer,
		.setter = &AyuSettings::setShowSavedMessagesInDrawer,
		.icon = { &st::menuIconSavedMessages },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showLReadToggleInDrawer"_q,
		.title = tr::ayu_LReadMessages(),
		.getter = &AyuSettings::showLReadToggleInDrawer,
		.setter = &AyuSettings::setShowLReadToggleInDrawer,
		.icon = { &st::ayuLReadMenuIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showSReadToggleInDrawer"_q,
		.title = tr::ayu_SReadMessages(),
		.getter = &AyuSettings::showSReadToggleInDrawer,
		.setter = &AyuSettings::setShowSReadToggleInDrawer,
		.icon = { &st::ayuSReadMenuIcon },
	});
	if (controller && controller->session().appConfig().walletAvailable()) {
		ayu.addSettingToggle({
			.id = u"ayu/showMoneyInDrawer"_q,
			.title = tr::lng_wallet_menu(),
			.getter = &AyuSettings::showMoneyInDrawer,
			.setter = &AyuSettings::setShowMoneyInDrawer,
			.icon = { &st::walletMenuIcon },
		});
	}
	if (controller && Api::NewsAvailable(&controller->session())) {
		ayu.addSettingToggle({
			.id = u"ayu/showNewsInDrawer"_q,
			.title = tr::lng_menu_news(),
			.getter = &AyuSettings::showNewsInDrawer,
			.setter = &AyuSettings::setShowNewsInDrawer,
			.icon = { &st::menuIconNews },
		});
	}
	ayu.addSettingToggle({
		.id = u"ayu/showNightModeToggleInDrawer"_q,
		.title = tr::lng_menu_night_mode(),
		.getter = &AyuSettings::showNightModeToggleInDrawer,
		.setter = &AyuSettings::setShowNightModeToggleInDrawer,
		.icon = { &st::menuIconNightMode },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showGhostToggleInDrawer"_q,
		.title = tr::ayu_GhostModeToggle(),
		.getter = &AyuSettings::showGhostToggleInDrawer,
		.setter = &AyuSettings::setShowGhostToggleInDrawer,
		.icon = { &st::ayuGhostIcon },
	});

#if defined Q_OS_WIN || defined Q_OS_MAC
	ayu.addSettingToggle({
		.id = u"ayu/showStreamerToggleInDrawer"_q,
		.title = tr::ayu_StreamerModeToggle(),
		.getter = &AyuSettings::showStreamerToggleInDrawer,
		.setter = &AyuSettings::setShowStreamerToggleInDrawer,
		.icon = { &st::ayuStreamerModeMenuIcon },
	});
#endif // Q_OS_WIN || Q_OS_MAC

	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuAppearance::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategoryAppearance,
	.icon = &st::menuIconPalette,
}, [](SectionBuilder &builder) {
	auto ayu = AyuSectionBuilder(builder);

	builder.addSkip();
	BuildFluida(builder, ayu);
#if defined Q_OS_WIN || defined Q_OS_MAC
	BuildLiquidGlass(builder, ayu);
#endif // Q_OS_WIN || Q_OS_MAC
	ayu.addSectionDivider();
	BuildAppIcon(builder, ayu);
	BuildAvatarCorners(builder, ayu);
	BuildAppearance(builder, ayu);
	BuildChatFolders(builder, ayu);
	BuildTrayElements(builder, ayu);
	BuildDrawerElements(builder, ayu);
	builder.addSkip();
});

} // namespace

rpl::producer<QString> AyuAppearance::title() {
	return tr::ayu_CategoryAppearance();
}

AyuAppearance::AyuAppearance(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuAppearance::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuAppearanceId() {
	return AyuAppearance::Id();
}

} // namespace Settings
