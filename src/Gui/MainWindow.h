#pragma once

#include <QMainWindow>

class QVulkanInstance;

namespace Gui {

class MainWindow : public QMainWindow
{
    Q_OBJECT

    public:

        explicit MainWindow(QVulkanInstance* instance, QWidget* parent = nullptr);
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------
} // namespace Gui -----------------------------------------------------------------------------------------------------
