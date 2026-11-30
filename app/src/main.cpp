// SPDX-License-Identifier: GPL-3.0-or-later
#include "jobs.h"
#include "types.h"

#include <QGuiApplication>
#include <QQuickView>
#include <QScreen>
#include <QtQml>

#include <asteroidapp.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(AsteroidApp::application(argc, argv));
    QScopedPointer<QQuickView> view(AsteroidApp::createView());

    registerTypes();
    view->setColor(Qt::black);
    view->setSource(QUrl(QStringLiteral("qrc:/Files/main.qml")));
    view->resize(app->primaryScreen()->size());
    view->show();
    const int result = app->exec();
    view.reset();
    // A thread that hangs in a file system is not waited for.
    if (!Jobs::shutdown())
        _exit(result);
    return result;
}
