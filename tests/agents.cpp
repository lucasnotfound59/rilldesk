#include "agentregistry.h"

#include <QDir>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

class AgentTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    QString root;
    QString fixture = qEnvironmentVariable("RELAY_AGENT_FIXTURE");
    QString args = R"(--acp "two words" "$HOME" ";")";

    std::unique_ptr<Agent> make(const QString &name, const char *mode) const {
        qputenv("RELAY_ADAPTER_CASE", mode);
        return std::unique_ptr<Agent>(AgentRegistry::create(name, fixture, name == "ACP" ? args : QString()));
    }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QVERIFY(QFileInfo::exists(fixture));
        root = home.filePath("test project");
        QVERIFY(QDir().mkpath(root));
        qputenv("HOME", QFile::encodeName(root));
        qputenv("USERPROFILE", QFile::encodeName(root));
    }

    void registry() {
        const auto pi = AgentRegistry::describe("Pi", fixture);
        QVERIFY(pi["available"].toBool());
        QVERIFY(pi["supportsReadOnly"].toBool());
        QVERIFY(pi["supportsEffort"].toBool());
        QCOMPARE(pi["executable"].toString(), fixture);
        const auto acp = AgentRegistry::describe("ACP", fixture, args);
        QVERIFY(acp["available"].toBool());
        QVERIFY(!acp["supportsReadOnly"].toBool());
        QVERIFY(!acp["supportsEffort"].toBool());
        QVERIFY(!AgentRegistry::describe("ACP", fixture, "\"oops")["available"].toBool());
        QVERIFY(!AgentRegistry::describe("Other", fixture)["available"].toBool());
        QVERIFY(!AgentRegistry::describe("Codex", "./relative")["available"].toBool());
        QVERIFY(!AgentRegistry::describe("Pi", fixture, "--flag")["available"].toBool());

        auto agent = make("Unknown", "unused");
        QSignalSpy finished(agent.get(), &Agent::finished);
        agent->start({root, {}, "test"});
        QCOMPARE(finished.size(), 1);
        QVERIFY(!finished.first()[0].toString().isEmpty());
    }

    void pi_data() {
        QTest::addColumn<QByteArray>("mode");
        QTest::newRow("new") << QByteArray("pi-new");
        QTest::newRow("legacy end event") << QByteArray("pi-legacy");
        QTest::newRow("restore with model and effort") << QByteArray("pi-resume");
        QTest::newRow("writable with extension") << QByteArray("pi-extension");
    }

    void nodeScript() {
        // Exercise interpreter discovery without relying on a Node installation.
        const auto previousPath = qgetenv("PATH");
        const auto restorePath = qScopeGuard([previousPath] { qputenv("PATH", previousPath); });
        const auto node = root + "/node" + QString(QSysInfo::kernelType() == "winnt" ? ".exe" : "");
        QVERIFY(QFile::copy(fixture, node));
        QFile script(root + "/entry point.js");
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.close();
        qputenv("PATH", QFile::encodeName(root + QDir::listSeparator()) + previousPath);
        qputenv("RELAY_ADAPTER_CASE", "pi-script");
        const auto info = AgentRegistry::describe("Pi", script.fileName());
        QCOMPARE(QFileInfo(info["interpreter"].toString()), QFileInfo(node));
        std::unique_ptr<Agent> agent(AgentRegistry::create("Pi", script.fileName()));
        QSignalSpy done(agent.get(), &Agent::finished);
        agent->start({root, {}, "hello\n世界"});
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toString(), "");
    }

    void pi() {
        QFETCH(QByteArray, mode);
        auto agent = make("Pi", mode.constData());
        QSignalSpy done(agent.get(), &Agent::finished);
        QSignalSpy ready(agent.get(), &Agent::threadReady);
        QSignalSpy answers(agent.get(), &Agent::assistant);
        QSignalSpy tools(agent.get(), &Agent::activity);
        QSignalSpy approvals(agent.get(), &Agent::approval);
        const bool resume = mode == "pi-resume";
        agent->start({root, resume ? "pi-thread" : "", "hello\n世界", resume ? "custom/model" : "",
                      mode == "pi-extension", resume ? "high" : ""});
        if (mode == "pi-extension") {
            QTRY_COMPARE(approvals.size(), 1);
            QCOMPARE(approvals.first().first().toMap()["detail"].toString(), "Proceed?");
            agent->decide(true);
        }
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toString(), "");
        QVERIFY(!done.first().last().toBool());
        QCOMPARE(ready.size(), 1);
        QCOMPARE(ready.first().first().toString(), "pi-thread");
        QCOMPARE(answers.size(), 2);
        QCOMPARE(answers.first()[1].toString(), "答");
        QCOMPARE(answers.last()[1].toString(), "答复");
        QVERIFY(answers.last()[2].toBool());
        const int tool = mode == "pi-extension" ? 1 : 0;
        QVERIFY(tools.size() > tool + 1);
        QCOMPARE(tools.at(tool)[1].toString(), "read");
        QCOMPARE(tools.at(tool + 1)[2].toString(), "read README.md");
        QCOMPARE(tools.at(tool + 1)[3].toString(), "test output");
        QCOMPARE(tools.last().last().toString(), "completed");
    }

    void piHandled() {
        auto agent = make("Pi", "pi-handled");
        QSignalSpy done(agent.get(), &Agent::finished);
        QSignalSpy ready(agent.get(), &Agent::threadReady);
        agent->start({root, {}, "hello\n世界"});
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toString(), "");
        QCOMPARE(ready.size(), 0);
    }

    void acp_data() {
        QTest::addColumn<QByteArray>("mode");
        QTest::newRow("new") << QByteArray("acp-new");
        QTest::newRow("load with model") << QByteArray("acp-load");
        QTest::newRow("resume") << QByteArray("acp-resume");
    }

    void acp() {
        QFETCH(QByteArray, mode);
        auto agent = make("ACP", mode.constData());
        QSignalSpy done(agent.get(), &Agent::finished);
        QSignalSpy answers(agent.get(), &Agent::assistant);
        QSignalSpy tools(agent.get(), &Agent::activity);
        QSignalSpy approvals(agent.get(), &Agent::approval);
        QSignalSpy ready(agent.get(), &Agent::threadReady);
        agent->start({root, mode == "acp-new" ? "" : "acp-thread", "hello\n世界", mode == "acp-load" ? "demo" : "", true});
        QTRY_COMPARE(approvals.size(), 1);
        const auto first = approvals.first().first().toMap();
        QVERIFY(first["canAccept"].toBool());
        QVERIFY(first["detail"].toString().contains("fixture"));
        agent->decide(true);
        QTRY_COMPARE(approvals.size(), 2);
        QVERIFY(!approvals.last().first().toMap()["canAccept"].toBool());
        agent->decide(true);
        QCOMPARE(approvals.size(), 2);
        agent->decide(false);
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toString(), "");
        QVERIFY(!done.first().last().toBool());
        QCOMPARE(ready.size(), 1);
        QCOMPARE(ready.first().first().toString(), "acp-thread");
        QCOMPARE(answers.size(), 7);
        QCOMPARE(answers.at(2)[1].toString(), "答复");
        QCOMPARE(answers.at(4)[1].toString(), "separate");
        QVERIFY(answers.at(2)[0] != answers.at(4)[0]);
        QCOMPARE(answers.last()[1].toString(), "finished");
        QVERIFY(answers.last()[2].toBool());
        QVERIFY(answers.at(2)[0] != answers.last()[0]);
        QCOMPARE(tools.size(), 2);
        QCOMPARE(tools.last()[1].toString(), "terminal");
        QCOMPARE(tools.last()[2].toString(), "test");
        QCOMPARE(tools.last()[3].toString(), "done");
        QCOMPARE(tools.last()[4].toString(), "completed");
    }

    void codex() {
        auto agent = make("Codex", "codex-stream");
        QSignalSpy done(agent.get(), &Agent::finished);
        QSignalSpy answers(agent.get(), &Agent::assistant);
        QSignalSpy tools(agent.get(), &Agent::activity);
        QSignalSpy approvals(agent.get(), &Agent::approval);
        agent->start({root, "c", "hello\n世界", {}, false, "medium"});
        QTRY_COMPARE(approvals.size(), 1);
        QCOMPARE(approvals.first().first().toMap()["scope"].toString(), "本轮允许");
        agent->decide(true);
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toString(), "");
        QCOMPARE(answers.size(), 0);
        QCOMPARE(tools.size(), 3);
        QCOMPARE(tools.at(1)[3].toString(), "output");
        QCOMPARE(tools.last()[3].toString(), "output");
        QCOMPARE(tools.last()[4].toString(), "completed");
    }

    void failures_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("mode");
        QTest::addColumn<QString>("thread");
        QTest::addColumn<QString>("expected");
        QTest::newRow("sandbox override") << "Codex" << QByteArray("codex-unsafe") << "c" << "沙箱";
        QTest::newRow("invalid Pi ID") << "Pi" << QByteArray("unused") << "../other" << "ID";
        QTest::newRow("mismatched Pi ID") << "Pi" << QByteArray("pi-mismatch") << "pi-thread" << "ID";
        QTest::newRow("no model") << "Pi" << QByteArray("pi-no-model") << "" << "模型";
        QTest::newRow("Pi rejection") << "Pi" << QByteArray("pi-failed") << "" << "test rejection";
        QTest::newRow("Pi final failure") << "Pi" << QByteArray("pi-error") << "" << "retry later";
        QTest::newRow("read-only ACP") << "ACP" << QByteArray("unused") << "" << "权限";
        QTest::newRow("unsupported ACP model") << "ACP" << QByteArray("acp-model") << "" << "missing";
        QTest::newRow("unsupported ACP version") << "ACP" << QByteArray("acp-version") << "" << "版本";
        QTest::newRow("unsupported ACP history") << "ACP" << QByteArray("acp-unavailable") << "thread" << "恢复";
        QTest::newRow("no stderr leak") << "Pi" << QByteArray("crash") << "" << "37";
        QTest::newRow("oversized frame") << "Pi" << QByteArray("oversized") << "" << "过大";
    }

    void failures() {
        QFETCH(QString, name);
        QFETCH(QByteArray, mode);
        QFETCH(QString, thread);
        QFETCH(QString, expected);
        auto agent = make(name, mode.constData());
        QSignalSpy done(agent.get(), &Agent::finished);
        agent->start({root, thread, "hello\n世界", mode == "acp-model" ? "missing" : "", mode.startsWith("acp-")});
        QTRY_COMPARE(done.size(), 1);
        const QString error = done.first().first().toString();
        QVERIFY2(error.contains(expected), qPrintable(error));
        QVERIFY(!error.contains("private stderr content"));
        QVERIFY(!done.first().last().toBool());
    }

    void interruption() {
        for (const QString name : {"Pi", "ACP", "Codex"}) {
            auto agent = make(name, name == "Pi" ? "pi-abort" : name == "ACP" ? "acp-cancel" : "idle");
            QSignalSpy done(agent.get(), &Agent::finished);
            QSignalSpy tools(agent.get(), &Agent::activity);
            QSignalSpy approvals(agent.get(), &Agent::approval);
            agent->start({root, {}, "hello\n世界", {}, name == "ACP"});
            if (name == "Pi")
                QTRY_COMPARE(tools.size(), 1);
            if (name == "ACP")
                QTRY_COMPARE(approvals.size(), 1);
            agent->interrupt();
            agent->interrupt();
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 2500);
            QVERIFY(done.first().last().toBool());
            QVERIFY(done.first().first().toString().isEmpty());
            if (name != "Codex")
                QVERIFY(QFileInfo::exists(root + "/" + name));
            if (name == "ACP")
                QVERIFY(approvals.last().first().toMap().isEmpty());
        }
    }
};

QTEST_GUILESS_MAIN(AgentTests)
#include "agents.moc"
