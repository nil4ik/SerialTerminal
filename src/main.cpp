#include "mainwindow.h"

#include <QApplication>
#include <QCoreApplication>

// Program start: sets the program name (used for the profiles folder
// and for remembered folders) and opens the main window.
int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    QCoreApplication::setOrganizationName("SerialTerminal");
    QCoreApplication::setApplicationName("SerialTerminal");

    MainWindow w;
    w.show();
    return a.exec();
}
