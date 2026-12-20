// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/tasks/tasks.h"

#include "api/api_common.h"
#include "api/api_transcribes.h"
#include "apiwrap.h"
#include "ayu/features/tasks/tasks_extractor.h"
#include "ayu/features/tasks/tasks_key.h"
#include "base/unixtime.h"
#include "boxes/abstract_box.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/boxes/choose_date_time.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/fields/password_input.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_session_controller.h"

#include "styles/style_basic.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_widgets.h"

#include <QtCore/QLocale>
#include <QtCore/QMimeData>
#include <QtCore/QPointer>
#include <QtGui/QDragEnterEvent>

namespace Ayu::Tasks {
namespace {

constexpr auto kMaxTitleLength = 200;
constexpr auto kMaxExcerptLength = 300;
constexpr auto kDefaultHour = 10;

struct Source {
	QString text;
	QString chat;
	QString link;
	std::vector<Message> messages;
};

class DropZone final : public Ui::RpWidget {
public:
	DropZone(QWidget *parent, Fn<MessageIdsList()> take)
	: RpWidget(parent)
	, _take(std::move(take)) {
		setAcceptDrops(true);
	}

	[[nodiscard]] MessageIdsList takeDropped() {
		return base::take(_dropped);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);

		const auto line = style::ConvertScale(2);
		const auto radius = style::ConvertScale(12);
		auto pen = QPen(_over
			? st::windowBgActive->c
			: st::windowActiveTextFg->c);
		pen.setWidth(line);
		pen.setStyle(Qt::DashLine);
		p.setPen(pen);
		p.setBrush(_over ? st::windowBgActive : st::windowBg);
		p.drawRoundedRect(
			rect().marginsRemoved({ line, line, line, line }),
			radius,
			radius);

		p.setPen(_over ? st::windowFgActive : st::windowActiveTextFg);
		p.setFont(st::semiboldFont);
		p.drawText(
			rect(),
			_over ? u"Отпусти"_q : u"В задачи"_q,
			style::al_center);
	}

	void dragEnterEvent(QDragEnterEvent *e) override {
		accept(e);
		setOver(true);
	}

	void dragMoveEvent(QDragMoveEvent *e) override {
		accept(e);
	}

	void dragLeaveEvent(QDragLeaveEvent *e) override {
		setOver(false);
	}

	void dropEvent(QDropEvent *e) override {
		_dropped = _take();
		accept(e);
		setOver(false);
	}

private:
	void accept(QDropEvent *e) {
		e->setDropAction(Qt::CopyAction);
		e->accept();
	}

	void setOver(bool over) {
		if (_over != over) {
			_over = over;
			update();
		}
	}

	Fn<MessageIdsList()> _take;
	MessageIdsList _dropped;
	bool _over = false;

};

[[nodiscard]] QString TextOf(not_null<HistoryItem*> item) {
	const auto text = item->originalText().text.trimmed();
	const auto &entry = item->history()->session().api().transcribes().entry(
		item);
	const auto spoken = (entry.pending || entry.failed || entry.toolong)
		? QString()
		: entry.result.trimmed();
	return (text.isEmpty() || spoken.isEmpty())
		? (text + spoken)
		: (text + '\n' + spoken);
}

[[nodiscard]] std::optional<Source> Collect(
		not_null<Main::Session*> session,
		const MessageIdsList &ids) {
	auto result = Source();
	auto texts = QStringList();
	auto found = false;
	for (const auto &id : ids) {
		const auto item = session->data().message(id);
		if (!item || !item->allowsForward()) {
			continue;
		}
		const auto text = TextOf(item);
		if (!text.isEmpty()) {
			texts.push_back(text);
			result.messages.push_back({
				.text = text,
				.sent = item->date(),
				.mine = item->out(),
			});
		}
		if (!found) {
			found = true;
			result.chat = item->history()->peer->name();
			if (item->hasDirectLink()) {
				result.link = session->api().exportDirectMessageLink(
					item,
					false);
			}
		}
	}
	if (!found) {
		return std::nullopt;
	}
	result.text = texts.join('\n');
	return result;
}

[[nodiscard]] QString Shortened(const QString &text, int limit) {
	return (text.size() > limit)
		? (text.left(limit - 1).trimmed() + QChar(0x2026))
		: text;
}

[[nodiscard]] TimeId DefaultDue() {
	return base::unixtime::serialize(QDateTime(
		QDate::currentDate().addDays(1),
		QTime(kDefaultHour, 0)));
}

[[nodiscard]] QString ErrorText(ExtractError error) {
	switch (error) {
	case ExtractError::Network:
		return u"Нет связи с Claude. Впиши задачу сам."_q;
	case ExtractError::Forbidden:
		return u"Claude отказал в доступе: у ключа нет прав "
			"или регион не поддерживается."_q;
	case ExtractError::Billing:
		return u"На счёте Claude API нет денег."_q;
	case ExtractError::RateLimit:
		return u"Лимит запросов к Claude исчерпан, попробуй позже."_q;
	case ExtractError::Refused:
		return u"Claude не стал разбирать это сообщение."_q;
	default:
		return u"Claude не смог разобрать сообщение."_q;
	}
}

void SaveReminder(
		not_null<Window::SessionController*> controller,
		const Source &source,
		const QString &title,
		TimeId due) {
	const auto session = &controller->session();
	auto text = QString(QChar(0x23F0)) + ' ' + title;
	text += u"\n\nИз чата: "_q + source.chat;
	if (!source.link.isEmpty()) {
		text += '\n' + source.link;
	}
	if (!source.text.isEmpty()) {
		text += u"\n\n"_q + Shortened(source.text, kMaxExcerptLength);
	}

	auto options = Api::SendOptions();
	options.scheduled = due;
	auto action = Api::SendAction(
		session->data().history(session->user()),
		options);
	action.clearDraft = false;
	auto message = Api::MessageToSend(action);
	message.textWithTags.text = text;

	const auto weak = base::make_weak(controller);
	session->api().sendMessage(
		std::move(message),
		std::nullopt,
		[=](bool sent) {
			if (const auto strong = weak.get()) {
				const auto when = QLocale(QLocale::Russian).toString(
					base::unixtime::parse(due),
					u"d MMMM, HH:mm"_q);
				strong->showToast(sent
					? (u"Напомню в «Избранном»: "_q + when)
					: u"Не получилось сохранить напоминание."_q);
			}
		});
}

void ShowTaskBox(
		not_null<Window::SessionController*> controller,
		Source source,
		const QString &title,
		TimeId due,
		const QString &note) {
	const auto weak = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Что сделать"_q),
			title));
		field->setMaxLength(kMaxTitleLength);

		const auto save = [=](TimeId date) {
			const auto text = field->getLastText().trimmed();
			if (text.isEmpty()) {
				field->showError();
				return;
			}
			if (const auto strong = weak.get()) {
				SaveReminder(strong, source, text, date);
			}
			box->closeBox();
		};
		auto args = Ui::ChooseDateTimeBoxArgs{
			.title = rpl::single(u"Новая задача"_q),
			.submit = rpl::single(u"Сохранить"_q),
			.done = save,
			.time = due ? due : DefaultDue(),
		};
		if (!note.isEmpty()) {
			args.description = rpl::single(note);
		}
		const auto descriptor = Ui::ChooseDateTimeBox(box, std::move(args));
		const auto collect = descriptor.collect;
		field->submits() | rpl::on_next([=] {
			if (const auto date = collect()) {
				save(date);
			}
		}, field->lifetime());
		if (title.isEmpty()) {
			box->setFocusCallback([=] { field->setFocusFast(); });
		}
	}));
}

void ShowKeyBox(
		not_null<Window::SessionController*> controller,
		const QString &note,
		Fn<void(QString)> done,
		Fn<void()> skip) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Ключ Claude API"_q));
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(note),
			st::boxLabel));
		box->addSkip(st::boxRowPadding.left() / 2);

		const auto wrap = box->addRow(object_ptr<Ui::RpWidget>(box));
		const auto field = Ui::CreateChild<Ui::PasswordInput>(
			wrap,
			st::defaultInputField,
			rpl::single(u"sk-ant-..."_q));
		field->move(0, 0);
		field->heightValue() | rpl::on_next([=](int height) {
			wrap->resize(wrap->width(), height);
		}, field->lifetime());
		wrap->widthValue() | rpl::on_next([=](int width) {
			field->resize(width, field->height());
		}, field->lifetime());

		const auto submit = [=] {
			const auto key = field->getLastText().trimmed();
			if (key.isEmpty()) {
				field->showError();
				return;
			}
			const auto callback = done;
			box->closeBox();
			callback(key);
		};
		QObject::connect(
			field,
			&Ui::MaskedInputField::submitted,
			field,
			submit);
		box->setFocusCallback([=] { field->setFocusFast(); });
		box->addButton(tr::lng_settings_save(), submit);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
		box->addLeftButton(rpl::single(u"Без ИИ"_q), [=] {
			const auto callback = skip;
			box->closeBox();
			callback();
		});
	}));
}

void Analyze(
	not_null<Window::SessionController*> controller,
	Source source,
	const QString &key);

void AskKey(
		not_null<Window::SessionController*> controller,
		Source source,
		const QString &note) {
	const auto weak = base::make_weak(controller);
	ShowKeyBox(controller, note, [=](QString key) {
		if (const auto strong = weak.get()) {
			if (!SaveKey(key)) {
				strong->showToast(
					u"Ключ не сохранился, спрошу ещё раз в следующий раз."_q);
			}
			Analyze(strong, source, key);
		}
	}, [=] {
		if (const auto strong = weak.get()) {
			ShowTaskBox(
				strong,
				source,
				Shortened(source.text.simplified(), kMaxTitleLength),
				0,
				QString());
		}
	});
}

void Analyze(
		not_null<Window::SessionController*> controller,
		Source source,
		const QString &key) {
	controller->showToast((source.messages.size() > 1)
		? u"Разбираю сообщения…"_q
		: u"Разбираю сообщение…"_q);

	const auto weak = base::make_weak(controller);
	Extract(key, source.messages, [=](Extracted result) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		} else if (result.error == ExtractError::BadKey) {
			AskKey(
				strong,
				source,
				u"Claude не принял сохранённый ключ. Вставь другой."_q);
			return;
		}
		const auto failed = (result.error != ExtractError::None);
		ShowTaskBox(
			strong,
			source,
			Shortened(
				failed ? source.text.simplified() : result.title,
				kMaxTitleLength),
			result.due,
			(failed
				? ErrorText(result.error)
				: result.due
				? QString()
				: u"Срока в тексте нет, поставил завтра на 10:00."_q));
	});
}

void Start(
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids) {
	const auto source = Collect(&controller->session(), ids);
	if (!source) {
		controller->showToast(u"Это сообщение нельзя сохранить."_q);
		return;
	} else if (source->text.isEmpty()) {
		ShowTaskBox(
			controller,
			*source,
			QString(),
			0,
			u"В сообщении нет текста, впиши задачу сам."_q);
		return;
	}
	const auto key = LoadKey();
	if (key.isEmpty()) {
		AskKey(
			controller,
			*source,
			u"Текст сообщений, которые ты сам отправишь в задачи, уйдёт "
			"в Claude (Anthropic). Ключ хранится только на этом "
			"компьютере в зашифрованном виде."_q);
	} else {
		Analyze(controller, *source, key);
	}
}

} // namespace

Fn<void()> ShowDropZone(
		not_null<QWidget*> parent,
		Window::SessionController *controller,
		const QMimeData *data) {
	if (!controller || !data->hasFormat(u"application/x-td-forward"_q)) {
		return nullptr;
	}
	const auto weak = base::make_weak(controller);
	const auto zone = QPointer<DropZone>(new DropZone(parent, [=] {
		const auto strong = weak.get();
		return strong
			? strong->session().data().takeMimeForwardIds()
			: MessageIdsList();
	}));
	const auto width = style::ConvertScale(180);
	const auto height = style::ConvertScale(96);
	const auto skip = style::ConvertScale(16);
	const auto top = style::ConvertScale(64);
	zone->setGeometry(
		std::max(parent->width() - width - skip, 0),
		top,
		width,
		height);
	zone->show();
	zone->raise();

	return [=] {
		if (!zone) {
			return;
		}
		const auto ids = zone->takeDropped();
		zone->hide();
		zone->deleteLater();
		if (const auto strong = weak.get(); strong && !ids.empty()) {
			Start(strong, ids);
		}
	};
}

void AddTaskAction(not_null<Ui::PopupMenu*> menu, HistoryItem *item) {
	if (!item
		|| item->isService()
		|| !item->isRegular()
		|| !item->allowsForward()) {
		return;
	}
	const auto session = &item->history()->session();
	AddTaskAction(menu, session, session->data().itemOrItsGroup(item));
}

void AddTaskAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<Main::Session*> session,
		MessageIdsList ids) {
	if (ids.empty()) {
		return;
	}
	menu->addAction(u"В задачи"_q, [=] {
		if (const auto controller = session->tryResolveWindow()) {
			Start(controller, ids);
		}
	}, &st::menuIconSchedule);
}

} // namespace Ayu::Tasks
