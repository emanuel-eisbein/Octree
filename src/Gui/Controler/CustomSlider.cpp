#include "CustomSlider.h"

#include <QVBoxLayout>
#include <QSlider>

namespace Gui::Controler { //-------------------------------------------------------------------------------------------

CustomSlider::CustomSlider(QLabel* label, QDoubleSpinBox* spinBox, QWidget* parent, int scale)
    : QWidget(parent)
{
    if (scale <= 0)
    {
        scale = 1000;
    }

    // 1000 -> 3 Nachkommastellen, 1000000 -> 6.
    int decimals = 0;
    for (int value = scale; value >= 10; value /= 10)
    {
        ++decimals;
    }

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addWidget(label);
    label->setAlignment(Qt::AlignCenter);

    auto* widget = new QWidget(this);
    auto* hLayout = new QHBoxLayout(widget);
    hLayout->setContentsMargins(0, 0, 0, 0);
    widget->setLayout(hLayout);
    layout->addWidget(widget);

    hLayout->addWidget(spinBox);

    spinBox->setDecimals(decimals);
    spinBox->setFixedWidth(100);

    auto* slider = new QSlider (Qt::Horizontal, widget);
    slider->setRange(int(spinBox->minimum() * scale), int(spinBox->maximum() * scale));
    slider->setValue(qRound(spinBox->value() * scale));

    connect
    (
        slider, 
        &QSlider::valueChanged,
        spinBox, 
        [spinBox, scale](int value)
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
        [slider, scale](double value)
        {
            slider->setValue(qRound(value * scale));
        }
    );

    hLayout->addWidget(slider);
}
//----------------------------------------------------------------------------------------------------------------------

}// namespace Gui::Controler -------------------------------------------------------------------------------------------