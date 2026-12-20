// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "data/data_types.h"

class HistoryItem;
class QMimeData;
class QWidget;

namespace Main {
class Session;
} // namespace Main

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Ayu::Tasks {

// Shows the "new task" corner while messages are being dragged.
// Call the result (if any) right after the drag is finished.
[[nodiscard]] Fn<void()> ShowDropZone(
	not_null<QWidget*> parent,
	Window::SessionController *controller,
	const QMimeData *data);

void AddTaskAction(not_null<Ui::PopupMenu*> menu, HistoryItem *item);
void AddTaskAction(
	not_null<Ui::PopupMenu*> menu,
	not_null<Main::Session*> session,
	MessageIdsList ids);

} // namespace Ayu::Tasks
