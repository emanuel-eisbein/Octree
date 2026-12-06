#include "LightView.h"

#include "Gui/GuiParameter.h"

#include <QPushButton>
#include <QColorDialog>
#include <QVBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QScrollArea>

#include <cassert>
#include <qboxlayout.h>
#include <qlabel.h>
#include <qslider.h>
#include <qspinbox.h>
#include <qwidget.h>

namespace {

class CustomSlider: public QWidget
{
    public:

        CustomSlider
        (
            QLabel* label, 
            QDoubleSpinBox* spinBox,
            QWidget* parent = nullptr
        )
        : QWidget(parent)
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

        ~CustomSlider() override = default;
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

namespace Gui { //------------------------------------------------------------------------------------------------------

LightView::LightView(LightParameter* param, QWidget* parent) : QWidget(parent), mParameter(param)
{
    assert(param != nullptr);

    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);

    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    scrollArea->setWidget(content);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->addWidget(scrollArea);
    
    QColor color = QColor::fromRgbF(mParameter->midColor1[0], mParameter->midColor1[1], mParameter->midColor1[2]);

    auto updateButtonColor = [this](QPushButton* button, const QColor& color)
    {
        QColor textColor = color.lightnessF() > 0.5 ? Qt::black : Qt::white;
        button->setStyleSheet
        (
            QString("QPushButton {background-color: %1; color: %2;}").arg(color.name(), textColor.name())
        );
    };

    color = QColor::fromRgbF(mParameter->lowColorR, mParameter->lowColorG, mParameter->lowColorB);
    auto* lowColorButton = new QPushButton("Low Color", parent);
    updateButtonColor(lowColorButton, color);

    connect(lowColorButton, &QPushButton::clicked,this, 
        [this, lowColorButton, updateButtonColor]()
        {
            QColor color = QColorDialog::getColor(color, this, "Base Color");
            if (!color.isValid()) return;
            color.getRgbF(&mParameter->lowColorR, &mParameter->lowColorG, &mParameter->lowColorB);
            updateButtonColor(lowColorButton, color);
        }
    );    

    layout->addWidget(lowColorButton);

    color = QColor::fromRgbF(mParameter->midColor1[0], mParameter->midColor1[1], mParameter->midColor1[2]);
    auto* midColor1Button = new QPushButton("Mid Color 1", parent);
    updateButtonColor(midColor1Button, color);

    connect(midColor1Button, &QPushButton::clicked,this, 
        [this, midColor1Button, updateButtonColor]()
        {
            QColor color = QColorDialog::getColor(color, this, "Base Color");
            if (!color.isValid()) return;
            color.getRgbF(&mParameter->midColor1[0], &mParameter->midColor1[1], &mParameter->midColor1[2]);
            updateButtonColor(midColor1Button, color);
        }
    );    

    layout->addWidget(midColor1Button);

    color = QColor::fromRgbF(mParameter->midColor2R, mParameter->midColor2G, mParameter->midColor2B);
    auto* midColor2Button = new QPushButton("Mid Color 2", parent);
    updateButtonColor(midColor2Button, color);

    connect(midColor2Button, &QPushButton::clicked,this, 
        [this, midColor2Button, updateButtonColor]()
        {
            QColor color = QColorDialog::getColor(color, this, "Base Color");
            if (!color.isValid()) return;
            color.getRgbF(&mParameter->midColor2R, &mParameter->midColor2G, &mParameter->midColor2B);
            updateButtonColor(midColor2Button, color);
        }
    );   
    
    layout->addWidget(midColor2Button);

    color = QColor::fromRgbF(mParameter->heightColorR, mParameter->heightColorG, mParameter->heightColorB);
    auto* heightColorButton = new QPushButton("Height Color", parent);
    updateButtonColor(heightColorButton, color);

    connect(heightColorButton, &QPushButton::clicked,this, 
        [this, heightColorButton, updateButtonColor]()
        {
            QColor color = QColorDialog::getColor(color, this, "Base Color");
            if (!color.isValid()) return;
            color.getRgbF(&mParameter->heightColorR, &mParameter->heightColorG, &mParameter->heightColorB);
            updateButtonColor(heightColorButton, color);
        }
    );   

    layout->addWidget(heightColorButton);

    auto* lightColor = new QPushButton("Light Color", parent);
    color = QColor::fromRgbF(mParameter->lightColor[0], mParameter->lightColor[1], mParameter->lightColor[2]);

    updateButtonColor(lightColor, color);

    connect(lightColor, &QPushButton::clicked,this, 
        [this, lightColor, updateButtonColor]()
        {
            QColor color = QColorDialog::getColor(color, this, "Light Color");
            if (!color.isValid()) return;
            color.getRgbF(&mParameter->lightColor[0], &mParameter->lightColor[1], &mParameter->lightColor[2]);
            updateButtonColor(lightColor, color);
        }
    );    

    layout->addWidget(lightColor);
    
    auto* ambientColor = new QPushButton("Abient Color", parent);
    color = QColor::fromRgbF(mParameter->ambientColor[0], mParameter->ambientColor[1], mParameter->ambientColor[2]);

    updateButtonColor(ambientColor, color);

    connect(ambientColor, &QPushButton::clicked,this, 
        [this, ambientColor, updateButtonColor]()
        {
            QColor color = QColorDialog::getColor(color, this, "Abient Color");
            if (!color.isValid()) return;
            color.getRgbF(&mParameter->ambientColor[0], &mParameter->ambientColor[1], &mParameter->ambientColor[2]);
            updateButtonColor(ambientColor, color);
        }
    );    

    layout->addWidget(ambientColor);

    auto* maxValueSpin = new QDoubleSpinBox(this);
    maxValueSpin->setRange(1, 1e4);
    maxValueSpin->setSingleStep(1);
    maxValueSpin->setValue(mParameter->maxValue);

    connect(maxValueSpin, &QDoubleSpinBox::valueChanged, this, [this](float value)
    {
        mParameter->maxValue = value;
    });

    auto* maxValueW = new CustomSlider(new QLabel("Max value", this), maxValueSpin, this);

    layout->addWidget(maxValueW);

    auto* lightIntensitySpin = new QDoubleSpinBox(parent);
    lightIntensitySpin->setRange(0.0, 1.0);
    lightIntensitySpin->setValue(mParameter->lightStrength);

    auto* lightStrengthW = new CustomSlider
    (
        new QLabel("Light Intensity", this),
        lightIntensitySpin,
        this
    );

    connect
    (
        lightIntensitySpin,
        &QDoubleSpinBox::valueChanged,
        this,
        [this](double value)
        {
            mParameter->lightStrength = float(value);
        }
    );

    layout->addWidget(lightStrengthW);

    auto* ambientStrengthSpin = new QDoubleSpinBox(parent);
    ambientStrengthSpin->setRange(0.0, 1.0);
    ambientStrengthSpin->setValue(mParameter->ambientStrength);

    auto* ambientStrengthW = new CustomSlider
    (
        new QLabel("Abient Intensity", this),
        ambientStrengthSpin,
        this
    );

    connect
    (
        ambientStrengthSpin,
        &QDoubleSpinBox::valueChanged,
        this,
        [this](double value)
        {
            mParameter->ambientStrength = float(value);
        }
    );

    layout->addWidget(ambientStrengthW);

    auto* diffuseStrengthSpin = new QDoubleSpinBox(parent);
    diffuseStrengthSpin->setRange(0.0, 1.0);
    diffuseStrengthSpin->setValue(mParameter->diffuseStrength);

    auto* diffuseStrengthW = new CustomSlider
    (
        new QLabel("Diffuse Intensity", this),
        diffuseStrengthSpin,
        this
    );

    connect
    (
        diffuseStrengthSpin,
        &QDoubleSpinBox::valueChanged,
        this,
        [this](double value)
        {
            mParameter->diffuseStrength = float(value);
        }
    );

    layout->addWidget(diffuseStrengthW);

    auto* specularStrengthSpin = new QDoubleSpinBox(parent);
    specularStrengthSpin->setRange(0.0, 1.0);
    specularStrengthSpin->setValue(mParameter->specularStrength);

    auto* specularStrengthW = new CustomSlider
    (
        new QLabel("Specular Intensity", this),
        specularStrengthSpin,
        this
    );

    connect
    (
        specularStrengthSpin,
        &QDoubleSpinBox::valueChanged,
        this,
        [this](double value)
        {
            mParameter->specularStrength = float(value);
        }
    );

    layout->addWidget(specularStrengthW);

    auto* shininessSpin = new QDoubleSpinBox(parent);
    shininessSpin->setRange(0.0, 500.0);
    shininessSpin->setValue(mParameter->shininess);

    auto* shininessW = new CustomSlider
    (
        new QLabel("Shininess", this),
        shininessSpin,
        this
    );

    connect
    (
        shininessSpin,
        &QDoubleSpinBox::valueChanged,
        this,
        [this](double value)
        {
            mParameter->shininess = float(value);
        }
    );

    layout->addWidget(shininessW);

    layout->addStretch();
}
//----------------------------------------------------------------------------------------------------------------------

LightView::~LightView()
{
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------