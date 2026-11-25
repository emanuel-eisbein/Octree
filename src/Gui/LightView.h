#pragma once

#include <QWidget>

namespace Gui {

class LightParameter;

// Widget, das ein QVulkanWindow einbettet.
//
// Das QVulkanWindow ist ein natives Fenster (QWindow) und kann nicht direkt in
// ein Widget-Layout gehaengt werden - dafuer braucht es einen Window-Container.
// Nach aussen ist GpuView ein ganz normales QWidget.
class LightView : public QWidget
{
    Q_OBJECT

    public:

        explicit LightView(LightParameter* param, QWidget* parent = nullptr);
        ~LightView();
        LightView(const LightView&) = delete;
        LightView(LightView&&) = delete;
        LightView& operator = (const LightView&) = delete;
        LightView& operator = (LightView&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

    private:

        LightParameter* mParameter{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
