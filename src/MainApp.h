#pragma once

#include <QObject>
#include <QTimer>
#include <QVulkanInstance>

#include <cstdint>
#include <memory>
#include <vector>

namespace Gui 
{
    class MainWindow;
    class VulkanWindow;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Graphics 
{
    class Scene;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Gpu 
{
    class VulkanEngine;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Simulation
{
    class Simulator;
}
//----------------------------------------------------------------------------------------------------------------------
class MainApp: public QObject
{
    Q_OBJECT

    using ScenePtr  = std::unique_ptr<Graphics::Scene>;
    using Scenes    = std::vector<ScenePtr>;
    using WindowPtr = std::unique_ptr<Gui::MainWindow>;
    using SimPtr    = std::unique_ptr<Simulation::Simulator>;
    using GpuEngine = Gpu::VulkanEngine;
    //------------------------------------------------------------------------------------------------------------------

    public:

        MainApp(QObject* parent);
        ~MainApp();
        //-------------------------------------------------------------------------------------------------------------- 

        void show();
        //-------------------------------------------------------------------------------------------------------------- 
    
    private slots:

        // Wird vom VulkanWindow ueber GpuView und MainWindow weitergereicht,
        // sobald Device und Engine bereit sind.
        void onVulkanIsReady(GpuEngine* engine);
        //-------------------------------------------------------------------------------------------------------------- 

        // Start/Stop des Simulations-Threads. Der Simulator wird erst beim
        // Aufbau der Simulationsszene angelegt.
        void onSimulationToggled(bool running);
        //-------------------------------------------------------------------------------------------------------------- 

        // Datei-Menue: Konfiguration laden bzw. den letzten Zustand speichern.
        // Beide Slots laufen nur bei gestoppter Simulation.
        void onOpenConfiguration(const QString& path);
        void onSaveConfiguration(const QString& path);
        //--------------------------------------------------------------------------------------------------------------

        // Wird vom VulkanWindow gemeldet, bevor Engine und Device zerstoert
        // werden. Gibt Simulator und Szenen frei, solange die GPU-Handles
        // noch gueltig sind.
        void onVulkanAboutToRelease();
        //-------------------------------------------------------------------------------------------------------------- 

        // Prueft, ob die Simulation ihre Instanzdaten veroeffentlicht hat, und
        // meldet dann die Simulationsszene an das Fenster. Laeuft nur, solange
        // die Initialisierung noch aussteht.
        void updateActiveScene();
        //-------------------------------------------------------------------------------------------------------------- 

    private:

        ScenePtr buildDefaultScene();
        ScenePtr buildSimulationScene();
        bool resizeSimulationInstances(uint32_t nAtoms);
        void updatedSimulationData();
        //--------------------------------------------------------------------------------------------------------------

        // Reihenfolge ist wichtig: Die Mitglieder werden in umgekehrter
        // Reihenfolge zerstoert. Die Instance muss das Fenster ueberleben, und
        // Szenen/Simulation muessen vor dem Fenster (und damit vor Device und
        // Engine) verschwinden.
        QVulkanInstance    mInstance;
        WindowPtr          mWindow;        
        Scenes             mScenes;
        SimPtr             mSimulation;
        QTimer             mSceneTimer;
        GpuEngine*         mEngine{nullptr};
        Gui::VulkanWindow* mVulkanWindow{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 

        // Nicht besitzende Zeiger; mScenes besitzt die Szenen.
        Graphics::Scene*   mDefaultScene{nullptr};
        Graphics::Scene*   mSimulationScene{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------
