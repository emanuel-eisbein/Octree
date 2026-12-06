#pragma once

#include <QWidget>
#include <qlabel.h>
#include <qspinbox.h>

class QLabel;
class QSpinBox;
//----------------------------------------------------------------------------------------------------------------------

namespace Gui::Controler { //-------------------------------------------------------------------------------------------

class CustomSlider: public QWidget
{
    public:

        // scale legt die Aufloesung des Sliders fest: slider = round(value * scale).
        // Die Nachkommastellen des SpinBox werden daraus abgeleitet (1000 -> 3).
        CustomSlider(QLabel* label, QDoubleSpinBox* spinBox, QWidget* parent = nullptr, int scale = 1000);
        ~CustomSlider() override = default;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

}// namespace Gui::Controler -------------------------------------------------------------------------------------------