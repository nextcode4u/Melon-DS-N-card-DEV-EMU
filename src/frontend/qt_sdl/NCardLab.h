// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class QMenuBar;
class QWidget;
namespace NCardLab {
void addMenu(QMenuBar*, QWidget*, int instance);
bool inheritControls();
int worker(int argc, char **argv);
}
