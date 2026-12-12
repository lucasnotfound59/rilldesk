#include "demo.h"
#include "store.h"

Demo::Demo(QString agent, QObject *parent) : Agent(parent), name(std::move(agent)) {
    timer.setInterval(48);
    connect(&timer, &QTimer::timeout, this, [this] {
        emit assistant("reply", answer.mid(offset, 2), false);
        offset += 2;
        if (offset >= answer.size()) {
            timer.stop();
            emit assistant("reply", answer, true);
            emit finished({}, false);
        }
    });
}

QVariantMap Demo::testRequest() {
    return {{"title", "请求运行命令"}, {"detail", "pnpm vitest run src/hooks/useSearch.test.ts"},
            {"reason", "验证防抖和请求取消是否符合预期。"}};
}

void Demo::start(const Turn &turn) {
    if (turn.prompt.contains("测试") || turn.prompt.contains("test", Qt::CaseInsensitive)) {
        emit approval(testRequest());
    } else if (turn.prompt.contains("代码") || turn.prompt.contains("防抖")) {
        emit diff(Store::demoPatch());
        stream("示例中，防抖计时器和请求都在清理函数里取消。\n\n```ts\nreturn () => {\n  clearTimeout(timer);\n  ctrl.abort();\n};\n```\n\n你可以在「文件变更」里逐行查看修改。");
    } else {
        stream(QStringLiteral("我是 **%1**，当前为离线演示。发送「查看代码」可以浏览示例变更，发送「运行测试」可以体验命令审批。\n\n要处理真实任务，请打开本地项目并使用已登录的 Codex CLI。").arg(name));
    }
}

void Demo::stream(const QString &text) {
    answer = text;
    timer.start();
}

void Demo::decide(bool accept) {
    emit approval({});
    if (accept) {
        emit activity("tests", "terminal", "运行了单元测试", testRequest()["detail"].toString()
                      + "\n\n✓ debounces rapid input\n✓ aborts on unmount\n\n2 passed · 0 failed  (演示)", "completed");
        stream("两项示例测试均已通过。连续输入只会发出一次请求，组件卸载后会取消未完成的请求。");
    } else {
        stream("已跳过测试。你仍可以查看文件变更，或发送「运行测试」重新发起审批。");
    }
}

void Demo::interrupt() {
    timer.stop();
    emit finished({}, true);
}
