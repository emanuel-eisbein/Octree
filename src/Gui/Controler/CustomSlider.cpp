#include "CustomSlider.h"

#include <QVBoxLayout>
#include <QSlider>

namespace Gui::Controler { //-------------------------------------------------------------------------------------------

CustomSlider::CustomSlider(QLabel* label, QDoubleSpinBox* spinBox, QWidget* parent): QWidget(parent)
{
    const int scale = 1000;

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 4, 0, 4);
    layout->setSpacing(8);
    layout->addWidget(label);
    label->setAlignment(Qt::AlignCenter);

    auto* widget = new QWidget(this);
    auto* hLayout = new QHBoxLayout(widget);
    hLayout->setContentsMargins(0, 0, 0, 0);
    widget->setLayout(hLayout);
    layout->addWidget(widget);

    hLayout->addWidget(spinBox);

    auto* slider = new QSlider (Qt::Horizontal, widget);
    slider->setRange(int(spinBox->minimum() * scale), int(spinBox->maximum() * scale));
    slider->setValue(int(spinBox->value() * scale));
    spinBox->setDecimals(3);
    spinBox->setFixedWidth(100);

    connect
    (
        slider, 
        &QSlider::valueChanged,
        spinBox, 
        [spinBox](int value)
        {
            spinBox->setValue(value * 1.0 / scale);
        }
    );

    // SpinBox -> Slider
    connect
    (
        spinBox,
        &QDoubleSpinBox::valueChanged,
        slider, 
        [slider](double value)
        {
            slider->setValue(qRound(value * scale));
        }
    );

    hLayout->addWidget(slider);
}
//----------------------------------------------------------------------------------------------------------------------

}// namespace Gui::Controler -------------------------------------------------------------------------------------------