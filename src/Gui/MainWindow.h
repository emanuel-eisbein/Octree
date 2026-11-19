#pragma once

#include <QMainWindow>

class QVulkanInstance;

namespace Gui {

class MainWindow : public QMainWindow
{
    Q_OBJECT

    public:

        explicit MainWindow(QVulkanInstance* instance, QWidget* parent = nullptr);
        ~MainWindow() = default;
        MainWindow(const MainWindow&) = delete;
        MainWindow(MainWindow&&) = delete;
        MainWindow& operator = (const MainWindow&) = delete;
        MainWindow& operator = (MainWindow&&) = delete;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------
} // namespace Gui -----------------------------------------------------------------------------------------------------
