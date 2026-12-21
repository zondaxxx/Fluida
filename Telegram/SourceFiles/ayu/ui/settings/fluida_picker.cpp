#include "ayu/ui/settings/fluida_picker.h"

#include "lang_auto.h"
#include "ayu/ui/fluida.h"
#include "ayu/ui/fluida_page.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "settings/sections/settings_chat.h"
#include "ui/effects/animations.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/continuous_sliders.h"
#include "window/themes/window_theme.h"
#include "window/window_controller.h"

#include "styles/style_ayu_styles.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

#include <QtCore/QPointer>
#include <QtGui/QImageReader>
#include <QtGui/QPainterPath>

namespace Settings {
namespace {

using Ayu::Fluida::Appearance;
using Ayu::Fluida::Mode;
using Ayu::Fluida::Wallpaper;

constexpr auto kPreviewDuration = crl::time(2400);
constexpr auto kSwitchDuration = crl::time(240);
constexpr auto kPapers = std::array{
	Wallpaper::Doodles, Wallpaper::Mountains, Wallpaper::Mesh,
};

struct FluidaPicker {
	Appearance draft = Ayu::Fluida::Current();
	std::array<QImage, kPapers.size()> images;
	QImage custom;
	QImage previous;
	bool keep = false;
	Ayu::Fluida::PaperChoice paperChoice = Ayu::Fluida::PaperChoice::Automatic;
	int dimming = Ayu::Fluida::Dimming();
	int tone = Core::App().settings().systemDarkModeEnabled()
		? 2
		: int(Window::Theme::IsNightMode());
	Ui::Animations::Simple playback;
	Ui::Animations::Simple selection;
	Ui::Animations::Simple paper;
	Ui::Animations::Simple light;
	Ui::Animations::Simple tint;
	QColor previousAccent;

	[[nodiscard]] QColor accent() const {
		const auto target = QColor::fromRgb(Ayu::Fluida::kAccents[draft.accent]);
		return tint.animating()
			? anim::color(previousAccent, target, anim::easeOutCubic(1., tint.value(1.)))
			: target;
	}

	[[nodiscard]] bool night() const {
		return (tone == 2)
			? Core::App().settings().systemDarkMode().value_or(Window::Theme::IsNightMode())
			: (tone == 1);
	}

	[[nodiscard]] QImage background() const {
		if (keep) {
			return custom;
		}
		const auto i = std::find(kPapers.begin(), kPapers.end(), draft.wallpaper);
		return images[(i == kPapers.end()) ? 0 : (i - kPapers.begin())];
	}
};

void DrawPaper(QPainter &p, const QRect &box, const QImage &image, int radius) {
	if (box.isEmpty() || image.isNull()) {
		return;
	}
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	auto path = QPainterPath();
	path.addRoundedRect(box, radius, radius);
	p.setClipPath(path, Qt::IntersectClip);
	auto crop = QRect(QPoint(), box.size().scaled(
		image.size(),
		Qt::KeepAspectRatio));
	crop.moveCenter(image.rect().center());
	p.drawImage(box, image, crop);
	p.restore();
}

void DrawConversation(
		QPainter &p,
		const QRect &box,
		const FluidaPicker &picker) {
	const auto &draft = picker.draft;
	const auto glass = draft.mode == Mode::Glass;
	if (box.width() < 4 * st::fluidaPreviewBar) {
		return;
	}
	const auto t = picker.playback.value(1.);
	const auto gap = st::fluidaGap;
	const auto line = st::lineWidth;
	const auto bar = st::fluidaPreviewBar;
	const auto dot = st::fluidaPreviewDot;
	const auto side = st::fluidaPreviewAvatar;
	const auto ink = QColor(17, 19, 21);
	const auto night = picker.night();
	const auto textColor = night ? QColor(Qt::white) : ink;
	const auto accent = picker.accent();
	const auto progress = [=](float64 start, float64 length) {
		return anim::easeOutCubic(1., std::clamp((t - start) / length, 0., 1.));
	};
	const auto surface = [&](QRect rect, int radius) {
		p.setPen(Qt::NoPen);
		p.setBrush(night
			? QColor(27, 27, 31, glass ? 184 : 249)
			: QColor(255, 255, 255, glass ? 201 : 249));
		p.drawRoundedRect(rect, radius, radius);
		if (glass) {
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(QColor(255, 255, 255, 58), line));
			p.drawRoundedRect(rect, radius, radius);
		}
	};
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	if (picker.paper.animating()) {
		DrawPaper(p, box, picker.previous, st::fluidaCardRadius);
		p.setOpacity(picker.paper.value(1.));
	}
	DrawPaper(p, box, picker.background(), st::fluidaCardRadius);
	p.setOpacity(1.);
	auto path = QPainterPath();
	path.addRoundedRect(box, st::fluidaCardRadius, st::fluidaCardRadius);
	p.setClipPath(path, Qt::IntersectClip);
	p.fillRect(box, QColor(0, 0, 0, 255 * picker.dimming / 100));
	const auto name = u"Fluida"_q;
	const auto top = QRect(
		box.x() + gap,
		box.y() + gap,
		side + st::fluidaPreviewName->width(name) + 4 * gap,
		bar);
	surface(top, bar / 2);
	const auto avatar = QPoint(top.x() + bar / 2, top.center().y());
	p.setPen(Qt::NoPen);
	p.setBrush(accent);
	p.drawEllipse(avatar, side / 2, side / 2);
	p.setFont(st::fluidaPreviewName);
	p.setPen(ink);
	p.drawText(QRect(top.x(), top.y(), bar, bar), Qt::AlignCenter, u"F"_q);
	p.setPen(textColor);
	p.drawText(top.adjusted(bar + gap / 2, 0, 0, 0),
		Qt::AlignVCenter | Qt::AlignLeft, name);
	const auto replay = QRect(box.right() - bar - gap, top.y(), bar, bar);
	surface(replay, bar / 2);
	const auto center = replay.center();
	const auto r = st::fluidaPreviewIcon / 2;
	p.setPen(QPen(textColor, line * 1.5, Qt::SolidLine, Qt::RoundCap));
	p.setBrush(Qt::NoBrush);
	p.drawArc(QRect(center - QPoint(r, r), QSize(2*r, 2*r)), 25 * 16, -295 * 16);
	const auto tip = center + QPoint(r, -r / 2);
	p.drawLine(tip, tip + QPoint(-dot, 0));
	p.drawLine(tip, tip + QPoint(0, -dot));
	const auto bottom = QRect(
		box.x() + gap,
		box.bottom() - gap - bar,
		box.width() - 3 * gap - bar,
		bar);
	surface(bottom, bar / 2);
	p.setFont(st::fluidaPreviewText);
	p.setPen(night ? QColor(220, 220, 227) : QColor(69, 71, 76));
	p.drawText(bottom.adjusted(2 * gap, 0, -gap, 0),
		Qt::AlignVCenter | Qt::AlignLeft,
		st::fluidaPreviewText->elided(
			tr::lng_fluida_preview_input(tr::now),
			bottom.width() - 3 * gap));
	const auto send = QPoint(replay.center().x(), bottom.center().y());
	p.setPen(Qt::NoPen);
	p.setBrush(accent);
	p.drawEllipse(send, bar / 2, bar / 2);
	p.setPen(QPen(ink, 2 * line, Qt::SolidLine, Qt::RoundCap));
	p.drawLine(send - QPoint(0, r), send + QPoint(0, r));
	p.drawLine(send - QPoint(0, r), send - QPoint(r, 0));
	p.drawLine(send - QPoint(0, r), send + QPoint(r, 0));
	const auto bubble = [&](const QString &text, bool out, float64 amount) {
		if (amount <= 0.) {
			return;
		}
		const auto height = st::fluidaBubble;
		const auto tail = out ? 3 * gap : 0;
		const auto width = std::min(
			box.width() - 4 * gap,
			st::fluidaPreviewText->width(text) + 3 * gap + tail);
		auto rect = QRect(
			out ? box.right() - width - gap : box.x() + gap,
			out ? bottom.top() - 2 * gap - height : top.bottom() + 2 * gap,
			width,
			height);
		rect.translate(0, int(base::SafeRound((1. - amount) * height)));
		p.save();
		p.setOpacity(amount);
		p.setPen(Qt::NoPen);
		p.setBrush(out ? accent : night ? QColor(39, 39, 43) : QColor(Qt::white));
		p.drawRoundedRect(rect, height / 2., height / 2.);
		p.setPen(out ? ink : textColor);
		p.drawText(rect.adjusted(0, 0, -tail, 0),
			Qt::AlignCenter,
			st::fluidaPreviewText->elided(text, width - gap * 2 - tail));
		if (out && t > .77) {
			p.setPen(QPen(ink, line * 1.5, Qt::SolidLine, Qt::RoundCap));
			auto check = QPoint(rect.right() - gap * 3, rect.center().y());
			for (auto i = 0; i != (t > .91 ? 2 : 1); ++i) {
				p.drawLine(check, check + QPoint(dot, dot));
				p.drawLine(check + QPoint(dot, dot), check + QPoint(3 * dot, -dot));
				check.rx() += dot;
			}
		}
		p.restore();
	};
	if (t < .25) {
		const auto rect = QRect(
			box.x() + gap, top.bottom() + 2 * gap, 6 * gap, st::fluidaBubble);
		surface(rect, rect.height() / 2);
		for (auto i = -1; i <= 1; ++i) {
			const auto pulse = std::sin((t * 8 - i * .12) * M_PI);
			p.setPen(Qt::NoPen);
			auto pulseColor = textColor;
			pulseColor.setAlpha(170 + int(pulse * 75));
			p.setBrush(pulseColor);
			p.drawEllipse(rect.center() + QPoint(i * gap, -int(pulse * dot / 2)),
				dot / 2, dot / 2);
		}
	} else {
		bubble(tr::lng_fluida_preview_in(tr::now), false, progress(.24, .16));
	}
	bubble(tr::lng_fluida_preview_out(tr::now), true, progress(.54, .2));
	p.restore();
}

void FillPicker(
		not_null<Ui::RpWidget*> raw,
		not_null<Window::Controller*> controller,
		Ui::GenericBox *setup) {
	using namespace Ayu::Fluida;
	const auto picker = raw->lifetime().make_state<FluidaPicker>();
	const auto gap = st::fluidaGap;
	const auto row = st::fluidaRow;
	const auto sample = st::fluidaPreviewHeight;
	const auto modes = std::array{ u"Mono"_q, u"Liquid Glass"_q };
	const auto tones = std::array{
		tr::lng_fluida_paper(tr::now),
		tr::lng_fluida_dark(tr::now),
		tr::lng_fluida_auto(tr::now),
	};
	const auto minWidth = [=](const auto &labels) {
		auto longest = 0;
		for (const auto &label : labels) {
			longest = std::max(longest, st::semiboldFont->width(label));
		}
		return (longest + 2 * gap) * int(labels.size());
	};
	const auto modeWidth = minWidth(modes);
	const auto toneWidth = minWidth(tones);
	const auto accentWidth = st::semiboldFont->width(
		tr::lng_fluida_accent(tr::now));
	const auto colorsWidth = (row + gap) * int(kAccents.size()) - gap;
	const auto adaptive = !setup && controller->sessionController();
	struct Layout {
		QRect modes;
		QRect tones;
		QRect preview;
		QRect paperTitle;
		QRect papers;
		QRect dimming;
		QRect accent;
		QRect colors;
		int applyY = 0;
	};
	const auto layout = [=](int width) {
		const auto paired = adaptive && width >= modeWidth + gap + toneWidth;
		const auto split = paired
			? std::clamp((width - gap) / 2, modeWidth, width - gap - toneWidth)
			: width;
		const auto toneX = paired ? split + gap : 0;
		const auto toneY = paired ? 0 : row + gap;
		const auto previewY = toneY + row + gap;
		const auto paperY = previewY + sample + gap + (setup ? 0 : row);
		const auto dimY = paperY + st::fluidaThumbnail + gap;
		const auto inlineColors = adaptive
			&& width >= accentWidth + gap + colorsWidth;
		const auto colorsX = inlineColors ? width - colorsWidth : 0;
		const auto colorsY = dimY + (setup ? 0 : inlineColors ? row : row * 2);
		return Layout{
			.modes = { 0, 0, split, row },
			.tones = { toneX, toneY, width - toneX, row },
			.preview = { 0, previewY, width, sample },
			.paperTitle = { 0, paperY - row, width, row },
			.papers = { 0, paperY, width, st::fluidaThumbnail },
			.dimming = { 0, dimY, width / 2, row },
			.accent = {
				0, dimY + row, inlineColors ? colorsX - gap : width, row },
			.colors = { colorsX, colorsY, width - colorsX, row },
			.applyY = colorsY + row + gap,
		};
	};
	const auto apply = Ui::CreateChild<Ui::RoundButton>(
		raw,
		(setup ? tr::lng_fluida_start() : tr::lng_settings_color_apply()),
		st::defaultActiveButton);
	apply->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	apply->setFullRadius(true);
	apply->setTextFgOverride(QColor(17, 19, 21));
	const auto refreshAccent = [=] {
		const auto accent = picker->accent();
		apply->setBrushOverride(QBrush(accent));
		apply->setRippleOverride(accent.darker(123));
	};
	refreshAccent();
	apply->setClickedCallback([=] {
		const auto weak = QPointer<Ui::GenericBox>(setup);
		const auto automatic = (picker->tone == 2);
		const auto night = picker->night();
		const auto commit = [=] {
			return Apply(picker->draft, night, picker->paperChoice, picker->dimming);
		};
		const auto reveal = !setup && (picker->draft != Current()
			|| night != Window::Theme::IsNightMode()
			|| picker->paperChoice == PaperChoice::Preset);
		const auto ok = reveal
			? ApplyWithReveal(controller, apply, commit)
			: commit();
		if (ok) {
			Core::App().settings().setSystemDarkModeEnabled(automatic);
			Core::App().saveSettingsDelayed();
		}
		if (ok && weak) {
			weak->closeBox();
			return;
		}
		controller->showToast(ok
			? tr::lng_box_done(tr::now)
			: Window::Theme::Background()->editingTheme()
			? tr::lng_theme_editor_cant_change_theme(tr::now)
			: tr::lng_theme_preview_invalid(tr::now));
	});
	raw->widthValue() | rpl::on_next([=](int width) {
		const auto applyY = layout(width).applyY;
		apply->setFullWidth(width);
		apply->move((width - apply->width()) / 2, applyY);
		raw->setFixedHeight(applyY + apply->height());
	}, apply->lifetime());
	const auto replay = Ui::CreateChild<Ui::AbstractButton>(raw);
	replay->setAccessibleName(tr::lng_fluida_preview_replay(tr::now));
	replay->setPointerCursor(true);
	raw->widthValue() | rpl::on_next([=](int width) {
		replay->setGeometry(layout(width).preview);
	}, replay->lifetime());
	if (!setup) {
		const auto slider = Ui::CreateChild<Ui::MediaSliderWheelless>(
			raw,
			st::autoDownloadLimitSlider);
		slider->setAccessibleName(tr::lng_fluida_dimming(tr::now));
		const auto change = [=](int value) {
			picker->dimming = value;
			raw->update();
		};
		slider->setPseudoDiscrete(
			81,
			[](int index) { return index; },
			picker->dimming,
			change,
			change);
		raw->widthValue() | rpl::on_next([=](int width) {
			const auto height = st::autoDownloadLimitSlider.seekSize.height();
			const auto label = layout(width).dimming;
			slider->setGeometry(
				label.width(),
				label.y() + (row - height) / 2,
				width - label.width(),
				height);
		}, slider->lifetime());
	}
	const auto play = [=] {
		if (!anim::Disabled() && !PowerSaving::On(PowerSaving::kAnimations)) {
			picker->playback.stop();
			picker->playback.start([=] { raw->update(); },
				0., 1., kPreviewDuration, anim::linear,
				Ui::Animations::Simple::Tracking::None);
		}
	};
	replay->setClickedCallback(play);
	raw->shownValue() | rpl::on_next([=](bool shown) {
		if (shown) {
			play();
		} else {
			picker->playback.stop();
		}
	}, raw->lifetime());
	raw->paintOn([=](QPainter &p) {
		const auto geometry = layout(raw->width());
		p.setPen(Qt::NoPen);
		p.setRenderHint(QPainter::Antialiasing);
		const auto segments = [&](QRect rect, int count, float64 offset) {
			const auto inset = 2 * st::lineWidth;
			const auto part = rect.width() / count;
			const auto radius = (row - 2 * inset) / 2.;
			p.setBrush(st::windowBgOver->c);
			p.drawRoundedRect(rect, row / 2., row / 2.);
			p.setBrush(st::windowBgRipple->c);
			p.drawRoundedRect(QRect(
				rect.x() + inset + qRound(part * offset),
				rect.y() + inset,
				part - 2 * inset,
				row - 2 * inset), radius, radius);
		};
		segments(geometry.modes, 2, picker->selection.value(
			picker->draft.mode == Mode::Glass ? 1. : 0.));
		segments(geometry.tones, 3, picker->light.value(picker->tone));
		DrawConversation(p, geometry.preview, *picker);
		if (!setup) {
			p.setFont(st::semiboldFont);
			p.setPen(st::windowFg);
			const auto half = geometry.dimming.width();
			const auto align = Qt::AlignVCenter | Qt::AlignLeft;
			if (picker->custom.isNull()) {
				p.drawText(QRect(0, geometry.paperTitle.y(), half, row), align,
					st::semiboldFont->elided(tr::lng_settings_section_background(tr::now), half));
			}
			const auto value = QString::number(picker->dimming) + u'%';
			const auto label = st::semiboldFont->elided(
				tr::lng_fluida_dimming(tr::now),
				std::max(0, half - st::semiboldFont->width(value) - 2 * gap));
			p.drawText(geometry.dimming, align, label + u' ' + value);
			p.drawText(geometry.accent, align,
				tr::lng_fluida_accent(tr::now));
		}
	});
	const auto choice = [=](
			int index,
			int count,
			QRect Layout::*area,
			const QString &label,
			Fn<void()> callback) {
		const auto button = Ui::CreateChild<Ui::AbstractButton>(raw);
		button->setPointerCursor(true);
		button->setAccessibleName(label);
		button->setClickedCallback([=] {
			const auto before = picker->background();
			const auto color = picker->accent();
			const auto index = picker->draft.accent;
			const auto motion = !anim::Disabled()
				&& !PowerSaving::On(PowerSaving::kAnimations);
			callback();
			if (motion && before.cacheKey() != picker->background().cacheKey()) {
				picker->previous = before;
				picker->paper.stop();
				picker->paper.start(
					[=] { raw->update(); },
					0., 1., kSwitchDuration, anim::easeOutCubic);
			}
			if (index != picker->draft.accent) {
				picker->playback.stop();
				picker->tint.stop();
				if (motion) {
					picker->previousAccent = color;
					picker->tint.start([=] {
						refreshAccent();
						raw->update();
					}, 0., 1., kSwitchDuration);
				}
			}
			refreshAccent();
			raw->update();
		});
		raw->widthValue() | rpl::on_next([=](int width) {
			const auto rect = layout(width).*area;
			const auto span = rect.width() + gap;
			const auto left = span * index / count;
			const auto right = span * (index + 1) / count - gap;
			button->setGeometry(
				rect.x() + left,
				rect.y(),
				std::max(0, right - left),
				rect.height());
		}, button->lifetime());
		return button;
	};
	for (auto i = 0; i != int(modes.size()); ++i) {
		const auto name = modes[i];
		const auto mode = i ? Mode::Glass : Mode::Mono;
		const auto button = choice(i, modes.size(), &Layout::modes, name, [=] {
			if (picker->draft.mode != mode) {
				const auto from = picker->selection.value(i ? 0. : 1.);
				picker->draft.mode = mode;
				if (!anim::Disabled() && !PowerSaving::On(PowerSaving::kAnimations)) {
					picker->selection.start(
						[=] { raw->update(); },
						from, i, kSwitchDuration, anim::easeOutCubic);
				}
			}
		});
		button->paintOn([=](QPainter &p) {
			const auto selected = picker->draft.mode == mode;
			p.setPen((selected || button->isOver())
				? st::windowFg->c : st::windowSubTextFg->c);
			p.setFont(st::semiboldFont);
			p.drawText(button->rect(), Qt::AlignCenter,
				st::semiboldFont->elided(name, button->width()));
		});
	}
	for (auto i = 0; i != int(tones.size()); ++i) {
		const auto name = tones[i];
		const auto button = choice(i, tones.size(), &Layout::tones, name, [=] {
			const auto from = picker->light.value(picker->tone);
			picker->tone = i;
			if (!anim::Disabled() && !PowerSaving::On(PowerSaving::kAnimations)) {
				picker->light.start(
					[=] { raw->update(); },
					from, i, kSwitchDuration, anim::easeOutCubic);
			}
		});
		button->paintOn([=](QPainter &p) {
			p.setPen((picker->tone == i || button->isOver())
				? st::windowFg->c : st::windowSubTextFg->c);
			p.setFont(st::semiboldFont);
			p.drawText(button->rect(), Qt::AlignCenter,
				st::semiboldFont->elided(name, button->width()));
		});
	}
	if (!setup) {
		const auto choose = Ui::CreateChild<Ui::LinkButton>(
			raw,
			tr::lng_settings_bg_from_file(tr::now));
		choose->setClickedCallback([=] {
			if (const auto session = controller->sessionController()) {
				ChooseChatBackgroundFromFile(session, raw);
			}
		});
		raw->widthValue() | rpl::on_next([=](int width) {
			choose->resizeToWidth(std::min(width / 2, choose->naturalWidth()));
			choose->moveToRight(
				0,
				layout(width).papers.y() - (row + choose->height()) / 2);
		}, choose->lifetime());
	}
	const auto current = choice(
		0,
		2,
		&Layout::paperTitle,
		tr::lng_fluida_current_wallpaper(tr::now),
		[=] {
			picker->keep = true;
			picker->paperChoice = PaperChoice::Current;
		});
	current->paintOn([=](QPainter &p) {
		p.setPen(picker->keep ? st::windowFg->c : st::windowActiveTextFg->c);
		p.setFont(st::semiboldFont);
		p.drawText(current->rect(), Qt::AlignVCenter | Qt::AlignLeft,
			st::semiboldFont->elided(current->accessibleName(), current->width()));
	});
	const auto refreshPaper = [=] {
		picker->paperChoice = PaperChoice::Automatic;
		picker->custom = QImage();
		picker->keep = Window::Theme::IsNonDefaultBackground();
		if (picker->keep) {
			picker->custom = Window::Theme::Background()->createCurrentImage().scaled(
				st::fluidaImageSize * style::DevicePixelRatio(),
				Qt::KeepAspectRatio,
				Qt::SmoothTransformation);
		}
		current->setVisible(!setup && !picker->custom.isNull());
		raw->update();
	};
	refreshPaper();
	Window::Theme::Background()->updates(
	) | rpl::on_next([=](const Window::Theme::BackgroundUpdate &update) {
		using Type = Window::Theme::BackgroundUpdate::Type;
		if (update.type == Type::ApplyingTheme) {
			picker->draft.wallpaper = Current().wallpaper;
			refreshPaper();
		} else if (update.type == Type::New) {
			refreshPaper();
			if (picker->keep) {
				picker->paperChoice = PaperChoice::Current;
			}
		}
	}, raw->lifetime());
	const auto names = std::array{ u"Doodles"_q, u"Mountains"_q, u"Mono"_q };
	for (auto i = 0; i != int(names.size()); ++i) {
		auto reader = QImageReader(WallpaperPath(kPapers[i]));
		reader.setScaledSize(reader.size().scaled(
			st::fluidaImageSize * style::DevicePixelRatio(),
			Qt::KeepAspectRatio));
		picker->images[i] = reader.read();
		const auto button = choice(
			i,
			names.size(),
			&Layout::papers,
			names[i],
			[=] {
				picker->keep = false;
				picker->paperChoice = PaperChoice::Preset;
				picker->draft.wallpaper = kPapers[i];
			});
		button->paintOn([=](QPainter &p) {
			const auto line = st::lineWidth;
			const auto inset = 3 * line;
			const auto radius = st::fluidaThumbnailRadius;
			const auto rect = button->rect();
			const auto selected = !picker->keep && (picker->draft.wallpaper == kPapers[i]);
			DrawPaper(p, rect.marginsRemoved(QMargins(
				inset, inset, inset, inset)), picker->images[i], radius);
			if (selected || button->isOver()) {
				p.setRenderHint(QPainter::Antialiasing);
				p.setBrush(Qt::NoBrush);
				p.setPen(QPen(selected
					? picker->accent()
					: st::windowSubTextFg->c, line * 2));
				p.drawRoundedRect(
					rect.adjusted(line, line, -line, -line),
					radius + line,
					radius + line);
			}
		});
	}
	for (auto i = 0; i != int(kAccents.size()); ++i) {
		const auto color = QColor::fromRgb(kAccents[i]);
		const auto button = choice(
			i,
			kAccents.size(),
			&Layout::colors,
			color.name(),
			[=] { picker->draft.accent = i; });
		button->paintOn([=](QPainter &p) {
			const auto center = button->rect().center();
			const auto line = st::lineWidth;
			const auto radius = std::max(0, std::min(
				button->width(),
				button->height()) / 2 - 4 * line);
			p.setRenderHint(QPainter::Antialiasing);
			if (picker->draft.accent == i && picker->tint.animating()) {
				const auto t = picker->tint.value(1.);
				const auto scale = .78 + .22 * anim::easeOutBack(1., t);
				p.translate(center);
				p.scale(scale, scale);
				p.translate(-center);
			}
			p.setPen(Qt::NoPen);
			p.setBrush(color);
			p.drawEllipse(center, radius, radius);
			if (picker->draft.accent == i || button->isOver()) {
				p.setBrush(Qt::NoBrush);
				p.setPen(QPen(st::windowFg->c, line));
				p.drawEllipse(center, radius + 2 * line, radius + 2 * line);
			}
			if (picker->draft.accent == i) {
				p.setPen(QPen(QColor(17, 19, 21), 2 * line,
					Qt::SolidLine, Qt::RoundCap));
				const auto step = radius / 3;
				p.drawLine(center + QPoint(-step, 0), center + QPoint(0, step));
				p.drawLine(center + QPoint(0, step), center + QPoint(step, -step));
			}
		});
	}
}

} // namespace

void SetupFluidaPicker(
		not_null<Ui::RpWidget*> raw,
		not_null<Window::Controller*> controller) {
	FillPicker(raw, controller, nullptr);
}

void ShowFluidaSetup(not_null<Window::Controller*> controller) {
	auto &settings = Core::App().settings();
	if (!Ayu::Fluida::Enabled()
		|| settings.readPref<bool>(Ayu::Fluida::kStyleChosen)) {
		return;
	}
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setStyle(st::fluidaSetupBox);
		box->setWidth(st::fluidaSetupWidth);
		auto title = object_ptr<Ui::RpWidget>(box);
		title->setFixedHeight(st::fluidaRow);
		title->paintOn([label = title.data()](QPainter &p) {
			const auto font = st::fluidaSetupTitle;
			p.setPen(st::windowFg->c);
			p.setFont(font);
			p.drawText(label->rect(), Qt::AlignCenter,
				font->elided(tr::lng_fluida_choose(tr::now), label->width()));
		});
		box->addRow(std::move(title));
		box->addSkip(st::fluidaGap);
		auto widget = object_ptr<Ui::RpWidget>(box);
		FillPicker(widget.data(), controller, box);
		box->addRow(std::move(widget));
		box->addSkip(st::fluidaGap);
		auto skip = object_ptr<Ui::LinkButton>(
			box,
			tr::lng_create_group_skip(tr::now));
		skip->setClickedCallback([=] { box->closeBox(); });
		box->addRow(std::move(skip), style::al_top);
		box->setShowFinishedCallback([] {
			Core::App().settings().writePref<bool>(Ayu::Fluida::kStyleChosen, true);
		});
	}));
}

} // namespace Settings
