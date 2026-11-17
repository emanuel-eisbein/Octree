#include "GpuView.h"
#include "Gpu/VulkanWindow.h"

#include <QColor>
#include <QPalette>
#include <QVBoxLayout>
#include <QVulkanInstance>

using namespace Gui;

GpuView::GpuView(QVulkanInstance* instance, QWidget* parent) : QWidget(parent)
{
    Q_ASSERT(instance);

    auto* vulkanWindow = new Gpu::VulkanWindow;
    vulkanWindow->setVulkanInstance(instance);
    mVulkanWindow = vulkanWindow;

    // Der Container steuert Geometrie und Sichtbarkeit des QWindow.
    auto* container = QWidget::createWindowContainer(vulkanWindow, this);
    container->setMinimumSize(320, 240);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // Ohne Focus-Policy bekommt das native Fenster keine Tastatur-Events.
    container->setFocusPolicy(Qt::StrongFocus);

    // Start ohne Aufblitzen: Container-Hintergrund = Clear-Farbe des Renderers
    // (#292A30; siehe VulkanRenderer).
    container->setAutoFillBackground(true);
    QPalette palette = container->palette();
    palette.setColor(QPalette::Window, QColor(0x29, 0x2A, 0x30));
    container->setPalette(palette);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(container);
}
//----------------------------------------------------------------------------------------------------------------------
