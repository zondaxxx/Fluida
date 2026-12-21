/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "platform/mac/main_window_mac.h"

#include "base/platform/mac/base_utilities_mac.h"
#include "base/platform/base_platform_info.h"
#include "base/options.h"
#include "boxes/about_box.h"
#include "boxes/peer_list_controllers.h"
#include "core/application.h"
#include "core/sandbox.h"
#include "data/components/promo_suggestions.h"
#include "data/stickers/data_custom_emoji.h"
#include "data/data_changes.h"
#include "data/data_forum_topic.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/admin_log/history_admin_log_inner.h"
#include "history/view/history_view_list_widget.h"
#include "history/history.h"
#include "history/history_inner_widget.h"
#include "history/history_widget.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_domain.h" // Domain::activeSessionValue
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_instance.h"
#include "platform/mac/touchbar/mac_touchbar_manager.h"
#include "platform/mac/global_menu_mac.h"
#include "platform/mac/native_event_mac.h"
#include "platform/mac/window_title_settings_mac.h"
#include "platform/platform_notifications_manager.h"
#include "platform/platform_specific.h"
#include "platform/platform_window_title.h"
#include "storage/localstorage.h"
#include "ui/platform/mac/ui_window_title_mac.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/menu/menu_toggle.h"
#include "ui/widgets/popup_menu.h"
#include "ui/dynamic_image.h"
#include "ui/dynamic_thumbnails.h"
#include "ui/painter.h"
#include "ui/unread_counter_format.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_menu_icons.h"
#include "styles/style_widgets.h"
#include "styles/style_window.h"

#include <QtCore/QPointer>
#include <QtGui/QContextMenuEvent>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QTextEdit>

#include <Cocoa/Cocoa.h>
#include <CoreFoundation/CFURL.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hidsystem/ev_keymap.h>
#include <QuartzCore/QuartzCore.h>

// AyuGram includes
#include "ayu/ayu_settings.h"
#include "ayu/ui/fluida.h"
#include "ayu/ui/liquid_glass.h"
#include "ui/style/style_core.h"
#include "window/themes/window_theme.h"


#if __MAC_OS_X_VERSION_MAX_ALLOWED < 260000
@interface NSGlassEffectView : NSView
- (void)setStyle:(NSInteger)style;
- (void)setCornerRadius:(CGFloat)radius;
@end
constexpr auto NSGlassEffectViewStyleClear = NSInteger(1);
#endif // __MAC_OS_X_VERSION_MAX_ALLOWED < 260000

@interface MainWindowObserver : NSObject {
}

- (id) init:(MainWindow::Private*)window;
- (void) activeSpaceDidChange:(NSNotification *)aNotification;
- (void) accessibilityDisplayOptionsChanged:(NSNotification *)notification;
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
- (void) darkModeChanged:(NSNotification *)aNotification;
#endif // Qt < 6.5.0
- (void) screenIsLocked:(NSNotification *)aNotification;
- (void) screenIsUnlocked:(NSNotification *)aNotification;

@end // @interface MainWindowObserver

namespace Platform {

namespace {

// When we close a window that is fullscreen we first leave the fullscreen
// mode and after that hide the window. This is a timeout for elaving the
// fullscreen mode, after that we'll hide the window no matter what.
constexpr auto kHideAfterFullscreenTimeoutMs = 3000;

constexpr auto kTitleUserpicSize = 16;
constexpr auto kTitleUserpicSkip = 5;
constexpr auto kTitleSideSkip = 8;
constexpr auto kHideChatAvatarPref = "window-title-hide-chat-avatar";

[[nodiscard]] NSView *CreateLiquidGlassView(NSRect frame) {
	if (@available(macOS 26.0, *)) {
		const auto glass = NSClassFromString(@"NSGlassEffectView");
		NSGlassEffectView *const view = [[glass alloc] initWithFrame:frame];
		if (view) {
			[view setStyle:NSGlassEffectViewStyleClear];
			return view;
		}
	}
	const auto view = [[NSVisualEffectView alloc] initWithFrame:frame];
	[view setMaterial:NSVisualEffectMaterialUnderWindowBackground];
	[view setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
	[view setState:NSVisualEffectStateFollowsWindowActiveState];
	return view;
}

[[nodiscard]] rpl::event_stream<> &TitleCustomizationChanges() {
	static auto result = rpl::event_stream<>();
	return result;
}

[[nodiscard]] QString TopicTitleIconData(not_null<Data::ForumTopic*> topic) {
	if (const auto iconId = topic->iconId()) {
		return Data::SerializeCustomEmojiId(iconId);
	}
	const auto general = topic->isGeneral();
	return Data::TopicIconEmojiEntity({
		.title = general ? Data::ForumGeneralIconTitle() : topic->title(),
		.colorId = general ? 0 : topic->colorId(),
	});
}

[[nodiscard]] std::shared_ptr<Ui::DynamicImage> DialogTitleUserpic(
		not_null<PeerData*> peer) {
	return peer->isSelf()
		? Ui::MakeSavedMessagesThumbnail()
		: peer->isRepliesChat()
		? Ui::MakeRepliesThumbnail()
		: Ui::MakeUserpicThumbnail(peer);
}

class DialogTitle final : public Ui::RpWidget {
public:
	explicit DialogTitle(not_null<Ui::Platform::TitleWidget*> title)
	: RpWidget(title.get())
	, _title(title) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
		_title->sizeValue() | rpl::on_next([=](QSize size) {
			resize(size);
		}, lifetime());
		rpl::merge(
			style::PaletteChanged(),
			_title->windowActiveValue() | rpl::to_empty
		) | rpl::on_next([=] {
			update();
		}, lifetime());
	}

	void setContent(const QString &text, Data::Thread *thread) {
		const auto topic = thread ? thread->asTopic() : nullptr;
		const auto peer = thread
			? thread->owningHistory()->peer.get()
			: nullptr;
		const auto iconData = topic ? TopicTitleIconData(topic) : QString();
		if (_peer != peer || _topicIconData != iconData) {
			_peer = peer;
			_topicIconData = iconData;
			_icon = topic
				? Ui::MakeEmojiThumbnail(
					&topic->owner(),
					_topicIconData,
					[] { return true; },
					[=] { return foreground(); })
				: peer
				? DialogTitleUserpic(peer)
				: nullptr;
			if (_icon) {
				_icon->subscribeToUpdates([=] { update(); });
			}
		}
		if (!_icon) {
			_text = {};
			_string = {};
			hide();
			return;
		}
		if (_text != text) {
			_text = text;
			_string.setText(_title->textStyle(), text);
		}
		show();
		update();
	}

protected:
	void paintEvent(QPaintEvent *event) override {
		if (!_icon) {
			return;
		}
		const auto full = kTitleUserpicSize + kTitleUserpicSkip
			+ _string.maxWidth();
		const auto windowView = reinterpret_cast<NSView*>(window()->winId());
		const auto nativeWindow = [windowView window];
		const auto zoom = [nativeWindow standardWindowButton:NSWindowZoomButton];
		const auto zoomRight = zoom
			? qCeil(NSMaxX([zoom convertRect:[zoom bounds] toView:nil]))
			: 0;
		const auto inset = zoomRight + kTitleSideSkip;
		const auto center = !WindowTitleAlignsLeft()
			&& (width() - 2 * inset >= full);
		const auto left = center ? ((width() - full) / 2) : inset;
		const auto textLeft = left + kTitleUserpicSize + kTitleUserpicSkip;
		const auto room = width() - textLeft - kTitleSideSkip;
		if (room <= 0) {
			return;
		}

		Painter p(this);
		const auto iconTop = (height() - kTitleUserpicSize) / 2;
		if (_topicIconData.isEmpty()) {
			p.drawImage(
				QPoint(left, iconTop),
				_icon->image(kTitleUserpicSize));
		} else {
			const auto size = Data::FrameSizeFromTag(
				Data::CustomEmojiSizeTag::Large) / style::DevicePixelRatio();
			p.setRenderHint(QPainter::SmoothPixmapTransform);
			p.drawImage(
				QRect(left, iconTop, kTitleUserpicSize, kTitleUserpicSize),
				_icon->image(size));
		}
		p.setPen(foreground());
		const auto top = (height() - _title->textStyle().font->height) / 2;
		_string.drawElided(p, textLeft, top, room);
	}

private:
	[[nodiscard]] QColor foreground() const {
		const auto &st = st::defaultWindowTitle;
		return (isActiveWindow() ? st.fgActive : st.fg)->c;
	}

	const not_null<Ui::Platform::TitleWidget*> _title;
	PeerData *_peer = nullptr;
	QString _topicIconData;
	std::shared_ptr<Ui::DynamicImage> _icon;
	QString _text;
	Ui::Text::String _string;

};

} // namespace

class MainWindow::Private {
public:
	explicit Private(not_null<MainWindow*> window);

	void setNativeWindow(NSWindow *window, NSView *view);
	void initIntegratedTitle();
	[[nodiscard]] bool dragArea(QPoint position) const;
	void titleDoubleClick();
	void updateLiquidGlass();
	void restoreContentLayer();
	void removeLiquidGlass();
	void updateLiquidGlassAppearance();
	void initTouchBar(
		NSWindow *window,
		not_null<Window::Controller*> controller);
	void setWindowBadge(const QString &str);

	void updateMarkdownState(Ui::MarkdownEnabledState state) {
		_markdownState = state;
	}

	~Private();

private:
	not_null<MainWindow*> _public;
	friend class MainWindow;

	rpl::variable<Ui::MarkdownEnabledState> _markdownState;

	NSWindow * __weak _nativeWindow = nil;
	NSView * __weak _nativeView = nil;
	CALayer * __weak _contentLayer = nil;
	NSView *_glassView = nil;
	NSColor *_savedWindowBackgroundColor = nil;
	BOOL _savedWindowOpaque = YES;
	BOOL _savedLayerOpaque = YES;
	BOOL _savedLayerMasksToBounds = NO;
	CGFloat _savedLayerRadius = 0.;

	MainWindowObserver *_observer = nullptr;
	RootTouchBar *_touchBar = nil;
	QPointer<DialogTitle> _dialogTitle;
	QPointer<Ui::PopupMenu> _titleMenu;
	bool _integratedTitle = false;

};

} // namespace Platform

@implementation MainWindowObserver {
	MainWindow::Private *_private;

}

- (id) init:(MainWindow::Private*)window {
	if (self = [super init]) {
		_private = window;
	}
	return self;
}

- (void) activeSpaceDidChange:(NSNotification *)aNotification {
}

- (void) accessibilityDisplayOptionsChanged:(NSNotification *)notification {
	Core::Sandbox::Instance().customEnterFromEventLoop([&] {
		_private->updateLiquidGlass();
	});
}

#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
- (void) darkModeChanged:(NSNotification *)aNotification {
	Core::Sandbox::Instance().customEnterFromEventLoop([&] {
		Core::App().settings().setSystemDarkMode(Platform::IsDarkMode());
	});
}
#endif // Qt < 6.5.0

- (void) screenIsLocked:(NSNotification *)aNotification {
	Core::App().setScreenIsLocked(true);
}

- (void) screenIsUnlocked:(NSNotification *)aNotification {
	Core::App().setScreenIsLocked(false);
}

@end // @implementation MainWindowObserver

namespace Platform {

bool WindowTitleChatIconShown() {
	return !Core::App().settings().readPref<bool>(kHideChatAvatarPref);
}

void SetWindowTitleChatIconShown(bool shown) {
	if (shown == WindowTitleChatIconShown()) {
		return;
	}
	Core::App().settings().writePref<bool>(kHideChatAvatarPref, !shown);
	TitleCustomizationChanges().fire({});
}

rpl::producer<> WindowTitleCustomizationChanges() {
	return TitleCustomizationChanges().events();
}

namespace {

#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
QString strNotificationAboutThemeChange() {
	const uint32 letters[] = { 0x75E86256, 0xD03E11B1, 0x4D92201D, 0xA2144987, 0x99D5B34F, 0x037589C3, 0x38ED2A7C, 0xD2371ABC, 0xDC98BB02, 0x27964E1B, 0x01748AED, 0xE06679F8, 0x761C9580, 0x4F2595BF, 0x6B5FCBF4, 0xE4D9C24E, 0xBA2F6AB5, 0xE6E3FA71, 0xF2CFC255, 0x56A50C19, 0x43AE1239, 0x77CA4254, 0x7D189A89, 0xEA7663EE, 0x84CEB554, 0xA0ADF236, 0x886512D4, 0x7D3FBDAF, 0x85C4BE4F, 0x12C8255E, 0x9AD8BD41, 0xAC154683, 0xB117598B, 0xDFD9F947, 0x63F06C7B, 0x6340DCD6, 0x3AAE6B3E, 0x26CB125A };
	return Platform::MakeFromLetters(letters);
}
#endif // Qt < 6.5.0

QString strNotificationAboutScreenLocked() {
	const uint32 letters[] = { 0x34B47F28, 0x47E95179, 0x73D05C42, 0xB4E2A933, 0x924F22D1, 0x4265D8EA, 0x9E4D2CC2, 0x02E8157B, 0x35BF7525, 0x75901A41, 0xB0400FCC, 0xE801169D, 0x4E04B589, 0xC1CEF054, 0xAB2A7EB0, 0x5C67C4F6, 0xA4E2B954, 0xB35E12D2, 0xD598B22B, 0x4E3B8AAB, 0xBEA5E439, 0xFDA8AA3C, 0x1632DBA8, 0x88FE8965 };
	return Platform::MakeFromLetters(letters);
}

QString strNotificationAboutScreenUnlocked() {
	const uint32 letters[] = { 0xF897900B, 0x19A04630, 0x144DA6DF, 0x643CA7ED, 0x81DDA343, 0x88C6B149, 0x5F9A3A15, 0x31804E13, 0xDF2202B8, 0x9BD1B500, 0x61B92735, 0x7DDF5D43, 0xB74E06C3, 0x16FF1665, 0x9098F702, 0x4461DAF0, 0xA3134FA5, 0x52B01D3C, 0x6BC35769, 0xA7CC945D, 0x8B5327C0, 0x7630B9A0, 0x4E52E3CE, 0xED7765E3, 0xCEB7862D, 0xA06B34F0 };
	return Platform::MakeFromLetters(letters);
}

} // namespace

MainWindow::Private::Private(not_null<MainWindow*> window)
: _public(window)
, _observer([[MainWindowObserver alloc] init:this]) {
	@autoreleasepool {

	[[[NSWorkspace sharedWorkspace] notificationCenter] addObserver:_observer selector:@selector(activeSpaceDidChange:) name:NSWorkspaceActiveSpaceDidChangeNotification object:nil];
	[[[NSWorkspace sharedWorkspace] notificationCenter]
		addObserver:_observer
		selector:@selector(accessibilityDisplayOptionsChanged:)
		name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
		object:nil];
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
	[[NSDistributedNotificationCenter defaultCenter] addObserver:_observer selector:@selector(darkModeChanged:) name:Q2NSString(strNotificationAboutThemeChange()) object:nil];
#endif // Qt < 6.5.0
	[[NSDistributedNotificationCenter defaultCenter] addObserver:_observer selector:@selector(screenIsLocked:) name:Q2NSString(strNotificationAboutScreenLocked()) object:nil];
	[[NSDistributedNotificationCenter defaultCenter] addObserver:_observer selector:@selector(screenIsUnlocked:) name:Q2NSString(strNotificationAboutScreenUnlocked()) object:nil];

	}
}

void MainWindow::Private::setWindowBadge(const QString &str) {
	@autoreleasepool {

	[[NSApp dockTile] setBadgeLabel:Q2NSString(str)];

	}
}

void MainWindow::Private::setNativeWindow(NSWindow *window, NSView *view) {
	removeLiquidGlass();
	_nativeWindow = window;
	_nativeView = view;
	if (!window) {
		return;
	}
	auto inner = [_nativeWindow contentLayoutRect];
	auto full = [_nativeView frame];
	_public->_customTitleHeight = std::max(
		int(base::SafeRound(full.size.height - inner.size.height)),
		0);
}

void MainWindow::Private::initIntegratedTitle() {
	if (!_public->isPrimary()) {
		return;
	}
	auto sessionLock = _public->controller().sessionControllerValue(
	) | rpl::map([](Window::SessionController *controller)
	-> rpl::producer<bool> {
		if (!controller) {
			return rpl::single(false);
		}
		auto &session = controller->session();
		return rpl::combine(
			session.termsLockValue(),
			session.promoSuggestions().setupEmailStateValue()
		) | rpl::map([](bool terms, Data::SetupEmailState email) {
			return terms || email != Data::SetupEmailState::None;
		});
	}) | rpl::flatten_latest();
	rpl::combine(
		Core::App().passcodeLockValue(),
		std::move(sessionLock),
		rpl::single(rpl::empty) | rpl::then(Ayu::Fluida::Changes())
	) | rpl::on_next([=](bool passcode, bool locked, const auto &) {
		const auto integrated = Ayu::Fluida::Enabled() && !passcode && !locked;
		if (_integratedTitle == integrated) {
			return;
		}
		_integratedTitle = integrated;
		if (_titleMenu) {
			_titleMenu->hideMenu(true);
		}
		_public->setTitleStyle(integrated
			? st::fluidaWindowTitle
			: st::defaultWindowTitle);
		_public->recountGeometryConstraints();
		_public->updateTitle();
	}, _public->lifetime());
	_public->setBodyTitleArea([=](QPoint position) {
		using Flag = Ui::WindowTitleHitTestFlag;
		const auto move = _integratedTitle
			? dragArea(position)
			: (position.y() < 0);
		return move ? (Flag::Move | Flag::Maximize) : Flag::None;
	});
}

bool MainWindow::Private::dragArea(QPoint position) const {
	if (!_integratedTitle
		|| _public->isFullScreen()
		|| QApplication::activePopupWidget()
		|| QApplication::activeModalWidget()) {
		return false;
	}
	const auto child = _public->body()->childAt(position);
	if (!child || !child->property("fluidaWindowDrag").toBool()) {
		return false;
	}
	if (const auto zoom = [_nativeWindow standardWindowButton:NSWindowZoomButton]) {
		const auto bounds = [zoom convertRect:[zoom bounds] toView:nil];
		if (position.x() < NSMaxX(bounds)
			&& position.y() < NSHeight([_nativeWindow frame]) - NSMinY(bounds)) {
			return false;
		}
	}
	return true;
}

void MainWindow::Private::titleDoubleClick() {
	const auto action = [[NSUserDefaults standardUserDefaults]
		stringForKey:@"AppleActionOnDoubleClick"];
	if ([action isEqualToString:@"Minimize"]) {
		[_nativeWindow performMiniaturize:nil];
	} else if (![action isEqualToString:@"None"]) {
		[_nativeWindow performZoom:nil];
	}
}

void MainWindow::Private::updateLiquidGlass() {
	@autoreleasepool {
		const auto view = reinterpret_cast<NSView*>(_public->internalWinId());
		const auto window = [view window];
		const auto superview = [view superview];
		if (_nativeWindow != window || _nativeView != view) {
			setNativeWindow(window, view);
		}
		const auto workspace = [NSWorkspace sharedWorkspace];
		const auto enabled = AyuSettings::getInstance().liquidGlass()
			&& ![workspace accessibilityDisplayShouldReduceTransparency];
		if (!enabled || !window || !superview) {
			removeLiquidGlass();
		} else if (!_glassView) {
			if (const auto glass = CreateLiquidGlassView([view frame])) {
				_glassView = glass;
				_savedWindowOpaque = [window isOpaque];
				_savedWindowBackgroundColor = [[window backgroundColor] retain];
				[glass setWantsLayer:YES];
				[glass setAutoresizingMask:
					NSViewWidthSizable | NSViewHeightSizable];
				updateLiquidGlassAppearance();
			}
		}
		if (_glassView) {
			[window setOpaque:NO];
			[window setBackgroundColor:[NSColor clearColor]];
			const auto layer = [view layer];
			if (_contentLayer != layer) {
				restoreContentLayer();
				_contentLayer = layer;
				_savedLayerOpaque = [layer isOpaque];
				_savedLayerRadius = [layer cornerRadius];
				_savedLayerMasksToBounds = [layer masksToBounds];
			}
			const auto titleHeight = NSHeight([window frame])
				- NSHeight([window contentLayoutRect]);
			const auto radius = _public->isFullScreen()
				? 0
				: std::min(
					qRound(titleHeight),
					Ayu::GlassRadius(st::glassWindowRadius));
			[layer setOpaque:NO];
			[layer setCornerRadius:radius];
			[layer setMasksToBounds:YES];
			[[_glassView layer] setCornerRadius:radius];
			[[_glassView layer] setMasksToBounds:YES];
			if (@available(macOS 26.0, *)) {
				if ([_glassView respondsToSelector:@selector(setCornerRadius:)]) {
					[(NSGlassEffectView*)_glassView setCornerRadius:radius];
				}
			}
			[_glassView setFrame:[view frame]];
			if ([_glassView superview] != superview) {
				[superview addSubview:_glassView
					positioned:NSWindowBelow
					relativeTo:view];
			}
		}
		_public->setLiquidGlassActive(_glassView != nil);
	}
}

void MainWindow::Private::restoreContentLayer() {
	[_contentLayer setOpaque:_savedLayerOpaque];
	[_contentLayer setCornerRadius:_savedLayerRadius];
	[_contentLayer setMasksToBounds:_savedLayerMasksToBounds];
	_contentLayer = nil;
}

void MainWindow::Private::removeLiquidGlass() {
	if (!_glassView) {
		return;
	}
	@autoreleasepool {
		[_glassView removeFromSuperview];
		[_glassView release];
		_glassView = nil;
		restoreContentLayer();
		[_nativeWindow setBackgroundColor:_savedWindowBackgroundColor];
		[_nativeWindow setOpaque:_savedWindowOpaque];
		[_savedWindowBackgroundColor release];
		_savedWindowBackgroundColor = nil;
	}
}

void MainWindow::Private::updateLiquidGlassAppearance() {
	if (!_glassView) {
		return;
	}
	@autoreleasepool {
		const auto name = Window::Theme::IsNightMode()
			? NSAppearanceNameDarkAqua
			: NSAppearanceNameAqua;
		[_glassView setAppearance:[NSAppearance appearanceNamed:name]];
	}
}

void MainWindow::Private::initTouchBar(
		NSWindow *window,
		not_null<Window::Controller*> controller) {
	if (!IsMac10_13OrGreater()) {
		return;
	}
	[NSApplication sharedApplication]
		.automaticCustomizeTouchBarMenuItemEnabled = true;

	_touchBar = [[RootTouchBar alloc]
		init:_markdownState.value()
		controller:controller
		domain:(&Core::App().domain())];
	[window
		performSelectorOnMainThread:@selector(setTouchBar:)
		withObject:_touchBar
		waitUntilDone:true];
}

MainWindow::Private::~Private() {
	removeLiquidGlass();
	[_touchBar invalidate];
	[_touchBar release];
	_touchBar = nil;
	if (_nativeWindow) {
		[_nativeWindow setTouchBar:nil];
	}
	@autoreleasepool {
		[[[NSWorkspace sharedWorkspace] notificationCenter]
			removeObserver:_observer];
		[[NSDistributedNotificationCenter defaultCenter]
			removeObserver:_observer];
	}
	[_observer release];
}

MainWindow::MainWindow(not_null<Window::Controller*> controller)
: Window::MainWindow(controller)
, _private(std::make_unique<Private>(this)) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
	// Qt can reset the native full-size content mask when flags change.
	setWindowFlag(Qt::ExpandedClientAreaHint);
	setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
#endif // Qt >= 6.9
	_hideAfterFullScreenTimer.setCallback([this] { hideAndDeactivate(); });
}

void MainWindow::closeWithoutDestroy() {
	NSWindow *nsWindow = [reinterpret_cast<NSView*>(winId()) window];

	auto isFullScreen = (([nsWindow styleMask] & NSWindowStyleMaskFullScreen) == NSWindowStyleMaskFullScreen);
	if (isFullScreen) {
		_hideAfterFullScreenTimer.callOnce(kHideAfterFullscreenTimeoutMs);
		[nsWindow toggleFullScreen:nsWindow];
	} else {
		hideAndDeactivate();
	}
}

void MainWindow::stateChangedHook(Qt::WindowState state) {
	_private->updateLiquidGlass();
	if (_hideAfterFullScreenTimer.isActive()) {
		_hideAfterFullScreenTimer.callOnce(0);
	}
}

void MainWindow::initHook() {
	_customTitleHeight = 0;
	if (auto view = reinterpret_cast<NSView*>(winId())) {
		if (auto window = [view window]) {
			_private->setNativeWindow(window, view);
			if (!base::options::lookup<bool>(
					Window::kOptionDisableTouchbar).value()) {
				_private->initTouchBar(window, &controller());
			} else {
				LOG(("Touch Bar was disabled from Experimental Settings."));
			}
		}
	}

	if (const auto title = titleWidget()) {
		title->installEventFilter(this);
	}
	_private->initIntegratedTitle();
	const auto &settings = AyuSettings::getInstance();
	rpl::combine(
		settings.liquidGlassValue(),
		settings.glassRoundnessValue()
	) | rpl::on_next([this] {
		_private->updateLiquidGlass();
	}, lifetime());
	rpl::combine(
		winIdValue(),
		shownValue(),
		screenValue()
	) | rpl::on_next([this] {
		InvokeQueued(this, [this] { _private->updateLiquidGlass(); });
	}, lifetime());
	style::PaletteChanged(
	) | rpl::on_next([this] {
		_private->updateLiquidGlassAppearance();
	}, lifetime());
	WindowTitleCustomizationChanges() | rpl::on_next([=] {
		updateTitle();
	}, lifetime());
	controller().sessionControllerValue(
	) | rpl::map([](const Window::SessionController *controller)
	-> rpl::producer<> {
		if (!controller) {
			return rpl::never<>();
		}
		using Flag = Data::TopicUpdate::Flag;
		return controller->session().changes().topicUpdates(
			Flag::Title | Flag::IconId | Flag::ColorId
		) | rpl::filter([=](const Data::TopicUpdate &update) {
			return update.topic.get()
				== controller->activeChatCurrent().topic();
		}) | rpl::to_empty;
	}) | rpl::flatten_latest() | rpl::on_next([=] {
		updateTitle();
	}, lifetime());
	Core::App().passcodeLockChanges() | rpl::on_next([=](bool locked) {
		if (locked && _private->_titleMenu) {
			_private->_titleMenu->hideMenu(true);
		}
	}, lifetime());

	Platform::GlobalMenuMarkdownState(
	) | rpl::on_next([this](Ui::MarkdownEnabledState state) {
		_private->updateMarkdownState(state);
	}, lifetime());
}

void MainWindow::updateWindowIcon() {
}

void MainWindow::setDialogTitle(const QString &text, Data::Thread *thread) {
	const auto canCustomize = !_private->_integratedTitle
		&& sessionController()
		&& !Core::App().passcodeLocked();
	if (!canCustomize || !WindowTitleChatIconShown()) {
		thread = nullptr;
	}
	if (!thread) {
		if (_private->_dialogTitle) {
			_private->_dialogTitle->setContent({}, nullptr);
		}
		setTitle(text);
		return;
	}
	const auto title = static_cast<Ui::Platform::TitleWidget*>(titleWidget());
	if (!title) {
		setTitle(text);
		return;
	}
	if (!_private->_dialogTitle) {
		_private->_dialogTitle = Ui::CreateChild<DialogTitle>(title);
	}
	// Keep the window list and accessibility title as plain text.
	title->setText({});
	setWindowTitle(text);
	_private->_dialogTitle->setContent(text, thread);
}

void MainWindow::showTitleContextMenu(QPoint position) {
	if (const auto old = _private->_titleMenu.data()) {
		old->hideMenu(true);
	}
	const auto menu = Ui::CreateChild<Ui::PopupMenu>(
		this,
		st::windowTitlePopup);
	_private->_titleMenu = menu;
	const auto addToggle = [&](
			QString label,
			bool checked,
			Fn<void()> callback,
			const style::icon &icon) {
		const auto action = menu->addAction(
			base::make_unique_q<Ui::Menu::Toggle>(
				menu->menu(),
				st::windowTitleMenu,
				label,
				std::move(callback),
				&icon,
				&icon));
		action->setCheckable(true);
		action->setChecked(checked);
	};
	addToggle(
		tr::lng_settings_title_chat_name(tr::now),
		!Core::App().settings().windowTitleContent().hideChatName,
		[] {
			auto &settings = Core::App().settings();
			auto content = settings.windowTitleContent();
			content.hideChatName = !content.hideChatName;
			settings.setWindowTitleContent(content);
			Core::App().saveSettingsDelayed();
		},
		st::menuIconUserHide);
	addToggle(
		tr::lng_settings_title_chat_icon(tr::now),
		WindowTitleChatIconShown(),
		[] { SetWindowTitleChatIconShown(!WindowTitleChatIconShown()); },
		st::menuIconProfile);
	menu->menu()->finishAnimating();
	menu->popup(position);
}

bool MainWindow::nativeEvent(
		const QByteArray &eventType,
		void *message,
		qintptr *result) {
	if (message && eventType == "NSEvent") {
		const auto event = static_cast<NSEvent*>(message);
		if (PossiblyTextTypingEvent(event)) {
			Core::Sandbox::Instance().customEnterFromEventLoop([&] {
				imeCompositionStartReceived();
			});
		} else if ([event type] == NSEventTypePressure) {
			const auto stage = [event stage];
			if (_lastPressureStage != stage) {
				_lastPressureStage = stage;
				if (stage == 2) {
					Core::Sandbox::Instance().customEnterFromEventLoop([&] {
						_forceClicks.fire(QCursor::pos());
					});
				}
			}
		}
	}
	return false;
}

void MainWindow::hideAndDeactivate() {
	hide();
}

void MainWindow::unreadCounterChangedHook() {
	updateDockCounter();
}

void MainWindow::updateDockCounter() {
	const auto counter = AyuSettings::getInstance().hideNotificationBadge()
		? 0
		: Core::App().unreadBadge();

	const auto string = !counter
		? QString()
		: FormatUnreadCounterShort(counter);
	_private->setWindowBadge(string);
}

bool MainWindow::eventFilter(QObject *obj, QEvent *evt) {
	QEvent::Type t = evt->type();
	if (t == QEvent::MouseButtonDblClick && _private->_integratedTitle) {
		const auto widget = qobject_cast<QWidget*>(obj);
		const auto event = static_cast<QMouseEvent*>(evt);
		if (widget && widget->window() == this
			&& event->button() == Qt::LeftButton
			&& _private->dragArea(body()->mapFromGlobal(event->globalPos()))) {
			_private->titleDoubleClick();
			event->accept();
			return true;
		}
	}
	if (t == QEvent::ContextMenu
		&& obj == titleWidget()
		&& sessionController()
		&& !Core::App().passcodeLocked()) {
		const auto event = static_cast<QContextMenuEvent*>(evt);
		showTitleContextMenu(event->globalPos());
		event->accept();
		return true;
	} else if (t == QEvent::FocusIn || t == QEvent::FocusOut) {
		if (qobject_cast<QLineEdit*>(obj)
			|| qobject_cast<QTextEdit*>(obj)
			|| dynamic_cast<HistoryInner*>(obj)
			|| dynamic_cast<HistoryView::ListWidget*>(obj)
			|| dynamic_cast<AdminLog::InnerWidget*>(obj)) {
			updateGlobalMenu();
		}
	}
	return Window::MainWindow::eventFilter(obj, evt);
}

MainWindow::~MainWindow() {
}

int32 ScreenNameChecksum(const QString &name) {
	return Window::DefaultScreenNameChecksum(name);
}

int32 ScreenNameChecksum(const QScreen *screen) {
	return ScreenNameChecksum(screen->name());
}

QString ScreenDisplayLabel(const QScreen *screen) {
	return screen ? screen->name() : QString();
}

} // namespace
