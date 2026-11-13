
#include "GpuView.h"
#include "Gpu/VulkanEngin.h"

#include <QVBoxLayout>
#include <QVulkanWindow>

using namespace Gui;

GpuView::GpuView(Gpu::VulkanEngin* engine, QWidget* parent): QWidget(parent)
{
    setMinimumSize(800, 600);

    // TODO only for develop
    //setAttribute(Qt::WA_StyledBackground, true);

    mVulkanWindow = new QVulkanWindow();  
    mVulkanWindow->setVulkanInstance(engine->instance()); 
    
    QWidget* container = QWidget::createWindowContainer(mVulkanWindow, this);

    container->setMinimumSize(800, 600);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(container);
}
//----------------------------------------------------------------------------------------------------------------------
