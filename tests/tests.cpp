#include "codex.h"
#include "review.h"
#include "ui.h"

#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

static QQuickItem *findItem(QQuickItem *parent, const QString &name) {
    if (parent->objectName() == name && parent->isVisible())
        return parent;
    for (auto *child : parent->childItems()) {
        if (auto *found = findItem(child, name))
            return found;
    }
    return nullptr;
}

static bool click(QQuickWindow *win, const QString &name) {
    // Polish pending QML layouts before mapping item coordinates, even on slow displays.
    QCoreApplication::processEvents();
    const auto frame = win->grabWindow();
    if (qEnvironmentVariableIsSet("RELAY_CAPTURE"))
        frame.save("step-" + name + ".png");
    auto *item = findItem(win->contentItem(), name);
    if (!item || !item->isEnabled())
        return false;
    const auto center = item->mapToScene(item->boundingRect().center()).toPoint();
    if (qEnvironmentVariableIsSet("RELAY_CAPTURE"))
        qInfo() << name << center;
    if (!QRect(QPoint(), win->size()).contains(center))
        return false;
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, center);
    QCoreApplication::processEvents();
    return true;
}

static QString field(Messages *messages, int row, const QByteArray &name) {
    return messages->index(row).data(messages->roleNames().key(name)).toString();
}

class Tests final : public QObject {
    Q_OBJECT
    QTemporaryDir workspace;
    QString fixture = qEnvironmentVariable("RELAY_FIXTURE");

private slots:
    void initTestCase() {
        QVERIFY(workspace.isValid());
        QVERIFY(QFileInfo::exists(fixture));
        QCoreApplication::setOrganizationName("RelayTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, workspace.path());
        setupUi();
    }

    void diff() {
        const auto demo = Review::files(Store::demoPatch());
        QCOMPARE(demo.size(), 3);
        const auto first = demo.first().toMap();
        QCOMPARE(first["name"].toString(), "useSearch.ts");
        QCOMPARE(first["added"].toInt(), 10);
        QCOMPARE(first["removed"].toInt(), 2);
        const auto lines = first["lines"].toList();
        QCOMPARE(lines.at(4).toMap()["old"].toString(), "11");
        QCOMPARE(lines.at(5).toMap()["number"].toString(), "11");
        const auto patch = Review::files("diff --git a/x y b/x y\r\n--- a/x y\r\n+++ /dev/null\r\n@@ -13 +0,0 @@\r\n--- removed\r\n");
        QCOMPARE(patch.first().toMap()["name"].toString(), "x y");
        QCOMPARE(patch.first().toMap()["removed"].toInt(), 1);
        const auto html = Review::highlight("    const a = '<b>&';");
        QVERIFY(html.contains("    <font"));
        QVERIFY(html.contains("&lt;b&gt;&amp;"));
    }

    void pagination() {
        Store store(":memory:");
        auto sid = store.addSession(1, "长会话", "Codex", 1);
        for (int i = 0; i < 325; ++i)
            store.addMessage(sid, "user", QString::number(i));
        Messages messages(store);
        messages.select(sid);
        QCOMPARE(messages.rowCount(), 80);
        while (messages.hasEarlier())
            QVERIFY(messages.earlier() > 0);
        QCOMPARE(messages.rowCount(), 325);
        for (int i = 0; i < 325; ++i)
            QCOMPARE(field(&messages, i, "body"), QString::number(i));
    }

    void sessionIsolation() {
        Workbench desk(":memory:");
        QVERIFY(desk.current()["waiting"].toBool());
        QVERIFY(!desk.send("测试"));
        desk.decide(false);
        QVERIFY(desk.current()["busy"].toBool());
        const auto original = desk.current()["id"].toLongLong();
        desk.newSession(2, "Pi");
        const auto pi = desk.current()["id"].toLongLong();
        QCOMPARE(desk.current()["agent"].toString(), "Pi");
        QVERIFY(desk.send("运行测试"));
        QVERIFY(desk.current()["waiting"].toBool());
        desk.select(original);
        QVERIFY(!desk.current()["waiting"].toBool());
        desk.stop();
        QVERIFY(!desk.current()["busy"].toBool());
        desk.select(pi);
        QCOMPARE(desk.messages()->rowCount(), 1);
        desk.decide(true);
        QTRY_VERIFY(!desk.current()["busy"].toBool());
        QCOMPARE(field(desk.messages(), 1, "statusText"), "completed");
        QCOMPARE(field(desk.messages(), 2, "kind"), "terminal");
        QVERIFY(field(desk.messages(), 3, "body").contains("通过"));
        desk.select(original);
        QCOMPARE(field(desk.messages(), desk.messages()->rowCount() - 1, "body"), "已停止生成");
    }

    void profileAndRestore() {
        const auto db = workspace.filePath("test.sqlite");
        const auto local = QUrl::fromLocalFile(workspace.path());
        for (auto prompt : {"stream", "resume"}) {
            Workbench desk(db);
            if (QString(prompt) == "stream") {
                desk.openProject(local);
                desk.openProject(local);
                QCOMPARE(desk.projects().size(), 4);
                QVERIFY(!desk.current()["demo"].toBool());
                desk.setExecutable(fixture);
                desk.rename("本地项目");
            } else {
                QCOMPARE(desk.executable(), fixture);
                QCOMPARE(desk.current()["title"].toString(), "本地项目");
                QCOMPARE(desk.current()["draft"].toString(), "draft");
                QCOMPARE(desk.changes().size(), 1);
                QCOMPARE(desk.messages()->rowCount(), 5);
                desk.configure("", true);
            }
            const int start = desk.messages()->rowCount();
            QVERIFY(desk.send(prompt));
            QTRY_VERIFY(desk.current()["waiting"].toBool());
            QCOMPARE(desk.current()["approval"].toMap()["detail"].toString(), "fixture test");
            desk.decide(true);
            QTRY_COMPARE(desk.current()["approval"].toMap()["title"].toString(), "请求修改文件");
            desk.decide(false);
            QTRY_VERIFY(!desk.current()["busy"].toBool());
            QCOMPARE(desk.messages()->rowCount(), start + 5);
            QCOMPARE(field(desk.messages(), start + 1, "body"), "答复");
            QCOMPARE(field(desk.messages(), start + 2, "details"), "passed");
            QCOMPARE(field(desk.messages(), start + 4, "statusText"), "declined");
            QCOMPARE(desk.changes().first().toMap()["name"].toString(), "test");
            desk.saveDraft("draft");
        }
    }

    void stdio() {
        Codex agent(fixture);
        QSignalSpy answers(&agent, &Agent::assistant);
        QSignalSpy approvals(&agent, &Agent::approval);
        QSignalSpy done(&agent, &Agent::finished);
        agent.start({workspace.path(), {}, "stream"});
        QTRY_COMPARE(approvals.size(), 1);
        QCOMPARE(answers.size(), 3);
        QCOMPARE(answers.at(0).at(1).toString(), "答");
        QCOMPARE(answers.at(1).at(1).toString(), "复");
        QVERIFY(answers.at(2).at(2).toBool());
        agent.decide(true);
        QTRY_COMPARE(approvals.size(), 2);
        agent.decide(false);
        QTRY_COMPARE(done.size(), 1);
        QVERIFY(done.first().first().toString().isEmpty());
    }

    void interruptAndErrors() {
        Codex agent(fixture);
        QSignalSpy activity(&agent, &Agent::activity);
        QSignalSpy done(&agent, &Agent::finished);
        agent.start({workspace.path(), {}, "wait"});
        QTRY_COMPARE(activity.size(), 1);
        agent.interrupt();
        QTRY_COMPARE(done.size(), 1);
        QVERIFY(done.first().last().toBool());
        for (auto scenario : {"invalid", "invalid-json", "missing"}) {
            const QString mode(scenario);
            Codex failed(mode == "missing" ? workspace.filePath("missing") : fixture);
            QSignalSpy errors(&failed, &Agent::finished);
            failed.start({workspace.path(), {}, scenario, mode});
            QTRY_COMPARE(errors.size(), 1);
            const auto message = errors.first().first().toString();
            QVERIFY2(message.contains(mode == "invalid" ? "model unavailable" :
                                      mode == "missing" ? "无法启动" : "JSONL"), qPrintable(message));
        }
    }

    void interface() {
        Workbench desk(":memory:");
        QQmlApplicationEngine engine;
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        loadUi(engine, desk);
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(win);
        win->resize(1400, 900);
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QTest::qWait(100);
        auto *root = win->contentItem();
        auto *review = findItem(root, "reviewPane");
        auto *content = findItem(root, "messageContent");
        auto *approval = findItem(root, "approvalCard");
        QVERIFY(content && approval && review);
        QCOMPARE(review->mapToScene(QPointF()).x(), 1400.0 - review->width());
        QCOMPARE(findItem(root, "sidebar")->width(), 252.0);
        QVERIFY(qAbs(approval->mapToScene(QPointF()).x() - 288.0) < 1);
        QCOMPARE(win->grabWindow().size(), win->size() * win->devicePixelRatio());
        QCOMPARE(content->mapToScene(QPointF()).x(), approval->mapToScene(QPointF()).x());
        QVERIFY(approval->mapToScene(approval->boundingRect().bottomRight()).y() < 744);
        QVERIFY(click(win, "changedFile1"));
        QCOMPARE(review->property("fileIndex").toInt(), 1);
        QVERIFY(click(win, "expandReview"));
        QVERIFY(win->property("expanded").toBool());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("expanded").toBool());
        QVERIFY(click(win, "approve"));
        QVERIFY(!desk.current()["waiting"].toBool());
        QTRY_VERIFY(!desk.current()["busy"].toBool());
        QVERIFY(click(win, "newSession"));
        QCOMPARE(desk.messages()->rowCount(), 0);
        QVERIFY(click(win, "editor"));
        QTest::keyClick(win, Qt::Key_A);
        QTest::keyClick(win, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClick(win, Qt::Key_B);
        QTRY_COMPARE(desk.current()["draft"].toString(), "a\nb");
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_VERIFY(desk.current()["busy"].toBool());
        QCOMPARE(field(desk.messages(), 0, "body"), "a\nb");
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!desk.current()["busy"].toBool());
        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(findItem(root, "search")->hasActiveFocus());
        QMetaObject::invokeMethod(win, "settings");
        QTest::qWait(50);
        QVERIFY(findItem(root, "codexPath"));
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!findItem(root, "codexPath"));
        QMetaObject::invokeMethod(win, "openFolder");
        auto *folder = win->findChild<QObject *>("folderPicker");
        QVERIFY(folder);
        QTRY_VERIFY(folder->property("visible").toBool());
        QMetaObject::invokeMethod(folder, "reject");
        QTRY_VERIFY(!folder->property("visible").toBool());
        desk.openProject(QUrl::fromLocalFile(workspace.path()));
        QMetaObject::invokeMethod(win, "settings");
        QTest::qWait(50);
        QVERIFY(findItem(root, "codexPath"));
        if (qEnvironmentVariableIsSet("RELAY_CAPTURE"))
            win->grabWindow().save("step-local.png");
        QVERIFY(click(win, "saveSettings"));
        QTRY_VERIFY(!findItem(root, "codexPath"));
        win->resize(800, 600);
        QTRY_VERIFY(!findItem(root, "sidebar"));
        QVERIFY(!findItem(root, "reviewPane"));
        QVERIFY(click(win, "toggleReview"));
        QTRY_VERIFY(findItem(root, "reviewPane"));
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!findItem(root, "reviewPane"));
        QCOMPARE(warnings.size(), 0);
    }
};

QTEST_MAIN(Tests)
#include "tests.moc"
