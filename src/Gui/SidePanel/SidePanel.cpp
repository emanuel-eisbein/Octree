#include "SidePanel.h"

using namespace Gui;

SidePanel::SidePanel(QWidget* parent): QWidget(parent)
{
    setFixedWidth(300);
    setAttribute(Qt::WA_StyledBackground, true);
}
//----------------------------------------------------------------------------------------------------------------------
