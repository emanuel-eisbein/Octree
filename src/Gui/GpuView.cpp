#include "GpuView.h"
#include "Gui/VulkanWindow.h"
#include "Gui/MainWindow.h"

#include <QPalette>
#include <QVBoxLayout>
#include <QVulkanInstance>

using namespace Gui;

GpuView::GpuView
(
    QVulkanInstance*  instance,
    MainWindow*       mainWindow,
    QWidget*          parent
)
    : QWidget(parent)
    , mMainWindow(mainWindow)
{
    Q_ASSERT(instance);
    Q_ASSERT(mainWindow);

    mVulkanWindow = new Gui::VulkanWindow(mainWindow);
    mVulkanWindow->setVulkanInstance(instance);   

    // Der Container steuert Geometrie und Sichtbarkeit des QWindow.
    auto* container = QWidget::createWindowContainer(mVulkanWindow, this);
    container->setMinimumSize(320, 240);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // Ohne Focus-Policy bekommt das native Fenster keine Tastatur-Events.
    container->setFocusPolicy(Qt::StrongFocus);

    // Start ohne Aufblitzen: Container-Hintergrund = Clear-Farbe des Renderers
    // (schwarz; siehe VulkanRenderer).
    container->setAutoFillBackground(true);
    QPalette palette = container->palette();
    palette.setColor(QPalette::Window, Qt::black);
    container->setPalette(palette);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(container);
}
//----------------------------------------------------------------------------------------------------------------------

GpuView::~GpuView()
{
    if (mVulkanWindow) 
    {
        delete mVulkanWindow;
        mVulkanWindow = nullptr;
    }
}
//----------------------------------------------------------------------------------------------------------------------
