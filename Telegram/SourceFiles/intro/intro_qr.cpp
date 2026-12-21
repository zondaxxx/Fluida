/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "intro/intro_qr.h"

#include "base/unixtime.h"
#include "boxes/abstract_box.h"
#include "core/application.h"
#include "core/core_cloud_password.h"
#include "core/update_checker.h"
#include "data/components/passkeys.h"
#include "data/data_passkey_deserialize.h"
#include "intro/intro_password_check.h"
#include "intro/intro_phone.h"
#include "intro/intro_widget.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_app_config.h"
#include "platform/platform_webauthn.h"
#include "qr/qr_generate.h"
#include "ui/boxes/confirm_box.h"
#include "ui/effects/radial_animation.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/buttons.h"
#include "ui/painter.h"

#include <QtGui/QPainterPath>

#include "styles/style_intro.h"

// AyuGram includes
#include "core/version.h"
#include "main/main_domain.h"
#include "ui/power_saving.h"


namespace Intro {
namespace details {
namespace {

constexpr auto kRevealDuration = crl::time(620);

[[nodiscard]] QString LoginTitle() {
	return tr::lng_url_auth_login_title(
		tr::now,
		lt_domain,
		AppDisplayName.utf16());
}

[[nodiscard]] float64 LayoutProgress(int height) {
	return std::clamp(
		(height - st::introMonoShort)
			/ float64(st::introMonoTall - st::introMonoShort),
		0.,
		1.);
}

[[nodiscard]] int QrSide(int height) {
	return anim::interpolate(
		st::introMonoQrSmall,
		st::introMonoQrSize,
		LayoutProgress(height));
}

void PaintInstructions(QPainter &p, QRect bounds, bool compact) {
	const auto title = LoginTitle();
	const auto first = tr::lng_intro_qr_step1(tr::now, tr::rich).text;
	const auto path = tr::lng_intro_qr_step2(tr::now, tr::rich).text;
	const auto last = tr::lng_intro_qr_step3(tr::now, tr::rich).text;
	const auto flags = Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap;
	const auto titleFont = compact
		? st::introMonoSmallTitle
		: st::introMonoTitle;
	const auto skip = st::introMonoScanSkip;
	const auto textHeight = [&](const QString &text) {
		return p.boundingRect(bounds, flags, text).height();
	};
	p.save();
	p.setFont(titleFont->f);
	const auto titleHeight = textHeight(title);
	p.setFont(st::introMonoScanText->f);
	const auto pathTop = titleHeight + skip + textHeight(first);
	const auto lastTop = pathTop + textHeight(path);
	const auto total = lastTop + textHeight(last);
	const auto scale = std::min(
		1.,
		(bounds.height() - skip) / float64(total));
	p.translate(
		bounds.x() + bounds.width() * (1. - scale) / 2.,
		bounds.y() + (bounds.height() - scale * total) / 2.);
	p.scale(scale, scale);
	const auto rect = QRect(0, 0, bounds.width(), total);
	p.setPen(st::windowSubTextFg->c);
	p.drawText(rect.translated(0, titleHeight + skip), flags, first);
	p.drawText(rect.translated(0, lastTop), flags, last);
	p.setPen(st::windowFg->c);
	p.drawText(rect.translated(0, pathTop), flags, path);
	p.setFont(titleFont->f);
	p.drawText(rect, flags, title);
	p.restore();
}

void PaintOrbit(QPainter &p, QPoint center, int side, float64 shown) {
	const auto pitch = st::introMonoOrbitPitch;
	const auto pulse = std::sin(shown * M_PI);
	const auto rings = side / (pitch * 3);
	const auto dots = int(M_PI * side / pitch);
	p.save();
	p.setPen(Qt::NoPen);
	p.setBrush(st::windowBgActive->b);
	p.setOpacity(.18 + .62 * pulse);
	for (auto j = 0; j != dots; ++j) {
		const auto phi = j * (2. * M_PI / dots);
		const auto wave = std::sin(phi * 3. - shown * 2. * M_PI);
		const auto dx = std::cos(phi);
		const auto dy = std::sin(phi);
		const auto edge = (1. + wave * .16) * (.68 + .18 * pulse);
		for (auto i = 0; i != rings; ++i) {
			const auto t = (i + .5) / rings - .5;
			const auto r = (edge + t * .4) * side;
			const auto radius = pitch * (.24 + .18 * pulse)
				* (1. - 4. * t * t)
				* std::max(0., 1. - std::abs(dy * r) * 2. / side);
			if (radius > st::lineWidth * .25) {
				p.drawEllipse(
					QPointF(center) + QPointF(dx * r, dy * r),
					radius,
					radius);
			}
		}
	}
	p.restore();
}

[[nodiscard]] not_null<Ui::RpWidget*> PrepareQrWidget(
		not_null<QWidget*> parent,
		rpl::producer<QByteArray> codes,
		rpl::producer<bool> active) {
	struct State {
		explicit State(Fn<void()> callback)
		: waiting(callback, st::defaultInfiniteRadialAnimation) {
		}

		Qr::Data data;
		QImage qr;
		QImage center = TelegramLogoImage();
		Ui::Animations::Simple shown;
		Ui::InfiniteRadialAnimation waiting;
	};
	class Code final : public Ui::RpWidget {
	public:
		using RpWidget::RpWidget;

		QAccessible::Role accessibilityRole() override {
			return QAccessible::Role::Graphic;
		}
		QString accessibilityName() override {
			return tr::lng_intro_qr_title(tr::now);
		}
	};
	const auto result = Ui::CreateChild<Code>(parent.get());
	const auto repaint = [=] {
		result->update(0, 0, result->width(), QrSide(parent->height()));
	};
	const auto state = result->lifetime().make_state<State>(repaint);
	style::PaletteChanged() | rpl::on_next([=] {
		state->center = TelegramLogoImage();
		result->update();
	}, result->lifetime());
	state->waiting.start();
	std::move(codes) | rpl::on_next([=](const QByteArray &code) {
		const auto first = !state->data.size;
		state->data = Qr::Encode(code, Qr::Redundancy::Quartile);
		state->qr = QImage();
		state->waiting.stop(anim::type::instant);
		state->shown.stop();
		if (first && !anim::Disabled() && !PowerSaving::On(PowerSaving::kAnimations)) {
			state->shown.start(repaint, 0., 1., kRevealDuration);
		}
		repaint();
	}, result->lifetime());
	std::move(active) | rpl::on_next([=](bool enabled) {
		state->shown.stop();
		state->data = Qr::Data();
		state->qr = QImage();
		if (enabled) {
			state->waiting.start();
		} else {
			state->waiting.stop(anim::type::instant);
		}
		repaint();
	}, result->lifetime());
	result->paintRequest() | rpl::on_next([=](QRect clip) {
		auto p = QPainter(result);
		auto hq = PainterHighQualityEnabler(p);
		const auto side = QrSide(parent->height());
		const auto center = QPoint(result->width() / 2, side / 2);
		if (clip.bottom() >= side) {
			PaintInstructions(
				p,
				QRect(0, side, result->width(), result->height() - side),
				LayoutProgress(parent->height()) < .45);
		}
		const auto ready = (state->data.size > 0);
		const auto shown = ready ? state->shown.value(1.) : 0.;
		PaintOrbit(p, center, side, shown);
		const auto logo = QRect(
			center.x() - st::introQrCenterSize / 2,
			center.y() - st::introQrCenterSize / 2,
			st::introQrCenterSize,
			st::introQrCenterSize);
		if (ready) {
			const auto max = std::min(
				side - 2 * st::introQrBackgroundSkip,
				st::introMonoQrInner);
			const auto ratio = style::DevicePixelRatio();
			const auto pixel = std::max(1, max * ratio / state->data.size);
			if (state->qr.width() != pixel * state->data.size) {
				state->qr = Qr::Generate(
					state->data,
					pixel,
					QColor(11, 20, 35),
					Qt::white);
				state->qr.setDevicePixelRatio(ratio);
			}
			p.save();
			if (shown < 1.) {
				const auto radius = side * shown * .75;
				auto reveal = QPainterPath();
				reveal.addEllipse(QPointF(center), radius, radius);
				p.setClipPath(reveal);
			}
			const auto card = QRect(
				center.x() - side / 2,
				center.y() - side / 2,
				side,
				side);
			const auto radius = st::introMonoQrRadius;
			p.setBrush(Qt::white);
			p.setPen(Qt::NoPen);
			p.drawRoundedRect(card, radius, radius);
			p.drawImage(
				center - QPoint(
					state->qr.width() / (2 * ratio),
					state->qr.height() / (2 * ratio)),
				state->qr);
			p.restore();
		}
		p.drawImage(logo, state->center);
		if (!anim::Disabled() && state->waiting.animating()) {
			const auto line = st::radialLine;
			const auto radial = state->waiting.computeState();
			auto pen = QPen(st::windowActiveTextFg->c);
			pen.setWidth(line);
			pen.setCapStyle(Qt::RoundCap);
			p.setOpacity(radial.shown);
			p.setPen(pen);
			p.drawArc(
				logo.marginsAdded({ line, line, line, line }),
				radial.arcFrom,
				radial.arcLength);
		}
	}, result->lifetime());
	return result;
}

} // namespace

QrWidget::QrWidget(
	QWidget *parent,
	not_null<Main::Account*> account,
	not_null<Data*> data)
: Step(parent, account, data)
, _refreshTimer([=] { refreshCode(); }) {
	setTitleText(rpl::single(QString()));
	setDescriptionText(rpl::single(QString()));
	setErrorCentered(true);

	cancelNearestDcRequest();

	account->mtpUpdates(
	) | rpl::on_next([=](const MTPUpdates &updates) {
		checkForTokenUpdate(updates);
	}, lifetime());

	setupControls();
	account->mtp().mainDcIdValue(
	) | rpl::on_next([=] {
		api().request(base::take(_requestId)).cancel();
		refreshCode();
	}, lifetime());

	account->appConfig().value(
	) | rpl::filter([=] {
		return !_passkey;
	}) | rpl::on_next([=] {
		setupPasskeyLink();
	}, lifetime());
}

QString QrWidget::accessibilityName() {
	return LoginTitle();
}

QString QrWidget::accessibilityDescription() {
	const auto phrases = {
		tr::lng_intro_qr_step1,
		tr::lng_intro_qr_step2,
		tr::lng_intro_qr_step3,
	};
	auto result = QString();
	auto index = 0;
	for (const auto &phrase : phrases) {
		result.append(QString::number(++index)).append(". ").append(phrase(tr::now)).append('\n');
	}
	return result;
}

void QrWidget::checkForTokenUpdate(const MTPUpdates &updates) {
	updates.match([&](const MTPDupdateShort &data) {
		checkForTokenUpdate(data.vupdate());
	}, [&](const MTPDupdates &data) {
		for (const auto &update : data.vupdates().v) {
			checkForTokenUpdate(update);
		}
	}, [&](const MTPDupdatesCombined &data) {
		for (const auto &update : data.vupdates().v) {
			checkForTokenUpdate(update);
		}
	}, [](const auto &) {});
}

void QrWidget::checkForTokenUpdate(const MTPUpdate &update) {
	update.match([&](const MTPDupdateLoginToken &data) {
		if (_requestId) {
			_forceRefresh = true;
		} else {
			_refreshTimer.cancel();
			refreshCode();
		}
	}, [](const auto &) {});
}

void QrWidget::submit() {
	goNextOrBack<PhoneWidget>();
}

rpl::producer<QString> QrWidget::nextButtonText() const {
	return rpl::single(QString());
}

bool QrWidget::hasBack() const {
	return stepBelow()
		|| Core::App().domain().maybeLastOrSomeAuthedAccount();
}

QPoint QrWidget::logoCenter() const {
	return _code->mapToParent(QPoint(_code->width() / 2, QrSide(height()) / 2));
}

void QrWidget::updateControlsGeometry() {
	const auto stack = anim::interpolate(
		st::introMonoCompactHeight,
		st::introMonoStackHeight,
		LayoutProgress(height()));
	const auto top = std::max(st::introBackButton.height, (height() - stack) / 2);
	const auto space = std::max(width() - 2 * st::introMonoInset, 0);
	const auto w = std::min(st::introMonoScanWidth, space);
	const auto buttonTop = top + stack - _skip->height();
	_code->setGeometry((width() - w) / 2, top, w, buttonTop - top);
	_failure->setGeometry(_code->rect());
	_retry->moveToLeft(
		(w - _retry->width()) / 2,
		_failure->height() / 2 + st::introMonoScanSkip);
	const auto &style = _skip->st();
	const auto needed = style.style.font->width(tr::lng_intro_qr_phone(tr::now))
		+ style.height - style.style.font->height;
	const auto buttonWidth = std::clamp(
		needed,
		style.width,
		std::max(style.width, space));
	if (_skip->width() != buttonWidth) {
		_skip->setFullWidth(buttonWidth);
	}
	_skip->moveToLeft((width() - _skip->width()) / 2, buttonTop);
	if (_passkey) {
		_passkey->moveToLeft(
			(width() - _passkey->width()) / 2,
			buttonTop + _skip->height());
	}
}

void QrWidget::setupControls() {
	_code = PrepareQrWidget(this, _qrCodes.events(), _qrActive.events());
	_failure = Ui::CreateChild<Ui::RpWidget>(_code);
	_failure->hide();
	_failure->paintOn([=](QPainter &p) {
		const auto area = _failure->rect();
		p.fillRect(area, st::windowBg->b);
		p.setPen(st::windowFg->c);
		p.setFont(st::introMonoScanText->f);
		p.drawText(
			area.adjusted(0, 0, 0, -area.height() / 2),
			Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWordWrap,
			tr::lng_fluida_qr_failed(tr::now));
	});
	_retry = Ui::CreateChild<Ui::RoundButton>(
		_failure,
		tr::lng_story_upload_retry(),
		st::introMonoPhoneButton);
	_retry->setFullRadius(true);
	_retry->setClickedCallback([=] { refreshCode(); });
	tr::lng_fluida_qr_failed() | rpl::on_next([=](const QString &text) {
		_retry->setAccessibleDescription(text);
		_failure->update();
	}, _failure->lifetime());
	_skip = Ui::CreateChild<Ui::RoundButton>(
		this,
		tr::lng_intro_qr_phone(),
		st::introMonoPhoneButton);
	_skip->setFullRadius(true);
	_skip->setClickedCallback([=] { submit(); });
	rpl::combine(
		sizeValue(),
		tr::lng_intro_qr_phone()
	) | rpl::on_next([=] {
		updateControlsGeometry();
		_code->update();
	}, lifetime());
}

void QrWidget::setupPasskeyLink() {
	Expects(!_passkey);

	if (!account().appConfig().settingsDisplayPasskeys()
		|| !Platform::WebAuthn::IsSupported()) {
		return;
	}
	_passkey = Ui::CreateChild<Ui::LinkButton>(
		this,
		QString(),
		st::introMonoLink);
	tr::lng_intro_qr_passkey() | rpl::on_next([=](const QString &text) {
		_passkey->setText(text);
		updateControlsGeometry();
	}, _passkey->lifetime());
	_passkey->show();
	_passkey->setClickedCallback([=] {
		const auto attempt = [=](
				const ::Data::Passkey::LoginData &loginData) {
			const auto initialDc = _passkeyLoginDc;
			Platform::WebAuthn::Login(loginData, crl::guard(this, [=](
					Platform::WebAuthn::LoginResult result) {
				if (result.userHandle.isEmpty()) {
					using Error = Platform::WebAuthn::Error;
					if (result.error == Error::UnsignedBuild) {
						Ui::show(Ui::MakeInformBox(
							tr::lng_settings_passkeys_unsigned_error()));
					}
					return;
				}
				::Data::FinishPasskeyLogin(
					api(),
					initialDc,
					result,
					[=](const MTPauth_Authorization &auth) { done(auth); },
					[=](QString error) {
						_passkeyLoginData = std::nullopt;
						if (error == u"SESSION_PASSWORD_NEEDED"_q) {
							sendCheckPasswordRequest();
						} else {
							Ui::show(Ui::MakeInformBox(error));
						}
					});
			}));
		};
		if (_passkeyLoginData
			&& (crl::now() - _passkeyLoginTime
				< crl::time(_passkeyLoginData->timeout))) {
			attempt(*_passkeyLoginData);
		} else {
			_passkeyLoginData = std::nullopt;
			const auto initedDc = api().instance().mainDcId();
			::Data::InitPasskeyLogin(api(), [=](
				const ::Data::Passkey::LoginData &loginData) {
				_passkeyLoginData = loginData;
				_passkeyLoginTime = crl::now();
				_passkeyLoginDc = initedDc;
				attempt(loginData);
			});
		}
	});
}

void QrWidget::refreshCode() {
	if (_requestId || _stopped) {
		return;
	}
	if (!_failure->isHidden()) {
		_failure->hide();
		_qrActive.fire(true);
		_skip->setFocus(Qt::OtherFocusReason);
	}
	_requestId = api().request(MTPauth_ExportLoginToken(
		MTP_int(ApiId),
		MTP_string(ApiHash),
		MTP_vector<MTPlong>(0)
	)).done([=](const MTPauth_LoginToken &result) {
		handleTokenResult(result);
	}).fail([=](const MTP::Error &error) {
		showTokenError(error);
	}).send();
}

void QrWidget::handleTokenResult(const MTPauth_LoginToken &result) {
	result.match([&](const MTPDauth_loginToken &data) {
		_requestId = 0;
		showToken(data.vtoken().v);

		if (base::take(_forceRefresh)) {
			refreshCode();
		} else {
			const auto left = data.vexpires().v - base::unixtime::now();
			_refreshTimer.callOnce(std::max(left, 1) * crl::time(1000));
		}
	}, [&](const MTPDauth_loginTokenMigrateTo &data) {
		importTo(data.vdc_id().v, data.vtoken().v);
	}, [&](const MTPDauth_loginTokenSuccess &data) {
		done(data.vauthorization());
	});
}

void QrWidget::showTokenError(const MTP::Error &error) {
	_requestId = 0;
	if (error.type() == u"SESSION_PASSWORD_NEEDED"_q) {
		sendCheckPasswordRequest();
	} else if (base::take(_forceRefresh)) {
		refreshCode();
	} else if (!MTP::IgnoreError(error)) {
		_refreshTimer.cancel();
		_qrActive.fire(false);
		_failure->show();
		_retry->setFocus(Qt::OtherFocusReason);
	}
}

void QrWidget::showToken(const QByteArray &token) {
	hideError();
	const auto encoded = token.toBase64(QByteArray::Base64UrlEncoding);
	_qrCodes.fire_copy("tg://login?token=" + encoded);
}

void QrWidget::importTo(MTP::DcId dcId, const QByteArray &token) {
	Expects(_requestId != 0);

	api().instance().setMainDcId(dcId);
	_requestId = api().request(MTPauth_ImportLoginToken(
		MTP_bytes(token)
	)).done([=](const MTPauth_LoginToken &result) {
		handleTokenResult(result);
	}).fail([=](const MTP::Error &error) {
		showTokenError(error);
	}).toDC(dcId).send();
}

void QrWidget::done(const MTPauth_Authorization &authorization) {
	finish(authorization);
}

void QrWidget::sendCheckPasswordRequest() {
	_requestId = api().request(MTPaccount_GetPassword(
	)).done([=](const MTPaccount_Password &result) {
		result.match([&](const MTPDaccount_password &data) {
			getData()->pwdState = Core::ParseCloudPasswordState(data);
			if (!data.vcurrent_algo() || !data.vsrp_id() || !data.vsrp_B()) {
				LOG(("API Error: No current password received on login."));
				goReplace<QrWidget>(Animate::Forward);
				return;
			} else if (!getData()->pwdState.hasPassword) {
				const auto callback = [=](Fn<void()> &&close) {
					Core::UpdateApplication();
					close();
				};
				Ui::show(Ui::MakeConfirmBox({
					.text = tr::lng_passport_app_out_of_date(),
					.confirmed = callback,
					.confirmText = tr::lng_menu_update(),
				}));
				return;
			}
			goReplace<PasswordCheckWidget>(Animate::Forward);
		});
	}).fail([=](const MTP::Error &error) {
		showTokenError(error);
	}).send();
}

void QrWidget::activate() {
	Step::activate();
	showChildren();

	if (base::take(_stopped)) {
		_qrActive.fire(true);
		refreshCode();
	}
	_skip->setFocus(Qt::OtherFocusReason);
}

void QrWidget::finished() {
	Step::finished();
	_stopped = true;
	_forceRefresh = false;
	_failure->hide();
	_qrActive.fire(false);
	hideError();
	_refreshTimer.cancel();
	cancelled();
	apiClear();
}

void QrWidget::cancelled() {
	api().request(base::take(_requestId)).cancel();
}

QImage TelegramLogoImage() {
	const auto size = QSize(st::introQrCenterSize, st::introQrCenterSize);
	auto result = QImage(
		size * style::DevicePixelRatio(),
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	result.setDevicePixelRatio(style::DevicePixelRatio());
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		p.setBrush(st::windowBgActive->b);
		p.setPen(Qt::NoPen);
		p.drawEllipse(QRect(QPoint(), size));
		st::introQrPlane.paintInCenter(p, QRect(QPoint(), size));
	}
	return result;
}

} // namespace details
} // namespace Intro
