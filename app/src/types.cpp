// SPDX-License-Identifier: GPL-3.0-or-later
#include "types.h"
#include "actions.h"
#include "directory.h"
#include "filedetails.h"
#include "picture.h"
#include "places.h"
#include "settings.h"
#include "textfile.h"

#include <QtQml>

void registerTypes()
{
    const char *uri = "org.asteroid.files";
    qmlRegisterType<Directory>(uri, 1, 0, "Directory");
    qmlRegisterType<FileDetails>(uri, 1, 0, "FileDetails");
    qmlRegisterType<Picture>(uri, 1, 0, "Picture");
    qmlRegisterType<Places>(uri, 1, 0, "Places");
    qmlRegisterType<TextModel>(uri, 1, 0, "TextModel");
    qmlRegisterSingletonType<Actions>(uri, 1, 0, "Actions", [](QQmlEngine *, QJSEngine *) -> QObject * {
        return new Actions;
    });
    qmlRegisterSingletonType<Settings>(uri, 1, 0, "Settings", [](QQmlEngine *, QJSEngine *) -> QObject * {
        return new Settings;
    });
}
