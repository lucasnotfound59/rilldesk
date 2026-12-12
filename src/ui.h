#pragma once

#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QQmlApplicationEngine>
#include <QStyleHints>
#include <QIcon>
#include "workbench.h"
#include "language.h"
#include "filetree.h"

inline void setupUi() {
    QQuickStyle::setStyle("Basic");
    qmlRegisterType<FileTree>("Relay", 1, 0, "FileTree");
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    for (const auto font : {"Inter-Regular", "Inter-SemiBold", "JetBrainsMono-Regular",
                            "NotoSansSC-Regular", "NotoSansSC-SemiBold", "lucide"}) {
        if (QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fonts/%1.ttf").arg(font)) < 0)
            qWarning() << "Unable to load font" << font;
    }
    for (auto script : {QChar::Script_Han, QChar::Script_Common})
        QFontDatabase::setApplicationFallbackFontFamilies(script, {"Noto Sans SC"});
    QFont base({"Inter", "Noto Sans SC"});
    base.setPixelSize(14);
    base.setHintingPreference(QFont::PreferNoHinting);
    QGuiApplication::setFont(base);
    QGuiApplication::setWindowIcon(QIcon(":/assets/relay.svg"));
}

inline void loadUi(QQmlApplicationEngine &engine, Workbench &desk, Language &language) {
    QObject::connect(&language, &Language::changed, &engine, &QQmlEngine::retranslate);
    QObject::connect(&language, &Language::changed, &desk, &Workbench::retranslate);
    engine.setInitialProperties({{"desk", QVariant::fromValue(&desk)},
                                 {"language", QVariant::fromValue(&language)}});
    engine.load(QUrl("qrc:/qml/Main.qml"));
}
