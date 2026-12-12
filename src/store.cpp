#include "store.h"
#include <QDateTime>
#include <QSqlError>
#include <QUuid>
#include <stdexcept>

Store::Store(const QString &path) {
    db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db.setDatabaseName(path);
    if (!db.open())
        throw std::runtime_error(db.lastError().text().toStdString());

    query("PRAGMA foreign_keys = ON");
    query("PRAGMA busy_timeout = 3000");
    query("CREATE TABLE IF NOT EXISTS projects (id INTEGER PRIMARY KEY, name TEXT, path TEXT UNIQUE, demo INTEGER)");
    query("CREATE TABLE IF NOT EXISTS sessions (id INTEGER PRIMARY KEY, project INTEGER REFERENCES projects(id),"
          " title TEXT, agent TEXT, updated INTEGER, thread TEXT, patch TEXT, draft TEXT, model TEXT,"
          " writable INTEGER DEFAULT 0, examplePending INTEGER DEFAULT 0)");
    query("CREATE TABLE IF NOT EXISTS messages (id INTEGER PRIMARY KEY, session INTEGER REFERENCES sessions(id),"
          " kind TEXT, body TEXT, details TEXT, state TEXT, time INTEGER)");
    query("CREATE INDEX IF NOT EXISTS timeline ON messages(session, id)");
    query("UPDATE messages SET state = 'interrupted' WHERE state = 'running'");
    if (!query("SELECT 1 FROM projects LIMIT 1").next())
        examples();
}

Store::~Store() {
    const QString connection = db.connectionName();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(connection);
}

QSqlQuery Store::query(const QString &sql, const QVariantList &values) const {
    QSqlQuery q(db);
    if (!q.prepare(sql))
        throw std::runtime_error(q.lastError().text().toStdString());
    for (const auto &v : values)
        q.addBindValue(v);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    return q;
}

qint64 Store::addProject(const QString &name, const QString &path, bool demo) {
    return query("INSERT INTO projects(name,path,demo) VALUES (?,?,?)",
                 {name, path, demo}).lastInsertId().toLongLong();
}

qint64 Store::addSession(qint64 project, const QString &title, const QString &agent, qint64 time) {
    return query("INSERT INTO sessions(project,title,agent,updated) VALUES (?,?,?,?)",
                 {project, title, agent, time}).lastInsertId().toLongLong();
}

Message Store::addMessage(qint64 session, const QString &kind, const QString &body, const QString &details,
                          const QString &state, qint64 time) {
    if (!time)
        time = QDateTime::currentMSecsSinceEpoch();
    auto q = query("INSERT INTO messages(session,kind,body,details,state,time) VALUES (?,?,?,?,?,?)",
                   {session, kind, body, details, state, time});
    return {q.lastInsertId().toLongLong(), kind, body, details, state, time};
}

void Store::updateMessage(const Message &msg) {
    query("UPDATE messages SET body=?, details=?, state=? WHERE id=?",
          {msg.body, msg.details, msg.state, msg.id});
}

QList<Message> Store::history(qint64 session, qint64 before, int count) const {
    auto q = query("SELECT id,kind,body,details,state,time FROM messages WHERE session=?"
                   " AND (?=0 OR id<?) ORDER BY id DESC LIMIT ?", {session, before, before, count});
    QList<Message> result;
    while (q.next()) {
        result.prepend({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toString(),
                        q.value(3).toString(), q.value(4).toString(), q.value(5).toLongLong()});
    }
    return result;
}

void Store::examples() {
    query("BEGIN");
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 minute = 60000;
    const auto atlas = addProject("atlas-web", "demo://atlas-web", true);
    const auto orbit = addProject("orbit-api", "demo://orbit-api", true);
    const auto kit = addProject("ui-kit", "demo://ui-kit", true);
    const auto primary = addSession(atlas, "优化搜索框防抖", "Codex", now);
    addMessage(primary, "user", "给搜索框加上 300ms 防抖，取消上一次未完成的请求，并补充单元测试。", {}, {}, now - minute);
    addMessage(primary, "assistant", "我先检查搜索组件，再把防抖和请求取消封装到同一个 Hook 里。",
               {}, {}, now - minute);
    addMessage(primary, "read", "读取了 2 个文件", "src/hooks/useSearch.ts\nsrc/components/SearchBox.tsx", "completed", now - minute);
    addMessage(primary, "search", "搜索了 useSearch 的调用位置", "src/components/SearchBox.tsx:18\nsrc/hooks/useSearch.test.ts:7", "completed", now - minute);
    addMessage(primary, "edit", "修改了 3 个文件", "src/hooks/useSearch.ts\nsrc/components/SearchBox.tsx\nsrc/hooks/useSearch.test.ts", "completed", now);
    addMessage(primary, "assistant", "已加上 **300ms 防抖**，并用 `AbortController` 取消上一次请求。\n\n测试覆盖了连续输入和组件卸载两种情况。现在可以运行测试了。", {}, {}, now);
    query("UPDATE sessions SET patch=?, examplePending=1 WHERE id=?", {demoPatch(), primary});

    auto example = [&](qint64 project, int minutes, const QString &title, const QString &agent,
                       const QString &question, const QString &answer) {
        const auto time = now - minutes * minute;
        const auto id = addSession(project, title, agent, time);
        addMessage(id, "user", question, {}, {}, time - minute);
        addMessage(id, "assistant", answer, {}, {}, time);
    };
    example(atlas, 26, "重构用户设置页", "Pi", "设置页怎么拆分？",
            "按职责拆成个人资料、通知偏好和外观三个表单。每个表单独立提交，只保存有变化的字段。");
    example(atlas, 125, "修复暗色闪烁", "Codex", "如何消除页面加载时的白屏闪烁？",
            "在首屏绘制之前读取本地主题偏好，并同步设置根节点的 `color-scheme`。没有保存偏好时，使用系统主题。");
    example(orbit, 240, "新增分页接口", "ACP", "写个分页请求示例。", "按更新时间倒序查询，每次取 20 条。\n\n```ts\nconst page = await list({ limit: 20, after: cursor });\n```");
    example(orbit, 1440, "整理 API 文档", "Codex", "接口文档还缺哪些内容？", "需要补充错误响应、游标失效和空结果这三个示例。");
    example(kit, 1530, "按钮组件键盘导航", "Pi", "按钮的键盘行为是什么？", "用 Tab 聚焦，按 Enter 或空格激活。禁用时跳过焦点。");
    query("COMMIT");
}

QString Store::demoPatch() {
    return QString::fromUtf8(R"(diff --git a/src/hooks/useSearch.ts b/src/hooks/useSearch.ts
--- a/src/hooks/useSearch.ts
+++ b/src/hooks/useSearch.ts
@@ -8,9 +8,17 @@
   const [items, setItems] = useState([]);
)" " " R"(
   useEffect(() => {
-    search(query).then(setItems);
+    const ctrl = new AbortController();
+    const timer = setTimeout(() => {
+      search(query, ctrl.signal)
+        .then(setItems)
+        .catch(handleError);
+    }, 300);
)" " " R"(
     return () => {
-      setItems([]);
+      clearTimeout(timer);
+      ctrl.abort();
     };
   }, [query]);
+
+  return items;
diff --git a/src/components/SearchBox.tsx b/src/components/SearchBox.tsx
--- a/src/components/SearchBox.tsx
+++ b/src/components/SearchBox.tsx
@@ -14,5 +14,4 @@
 export function SearchBox() {
   const [query, setQuery] = useState('');
-  const [items, setItems] = useState([]);
-  useEffect(() => load(query), [query]);
+  const items = useSearch(query);
   return <Results items={items} />;
diff --git a/src/hooks/useSearch.test.ts b/src/hooks/useSearch.test.ts
--- a/src/hooks/useSearch.test.ts
+++ b/src/hooks/useSearch.test.ts
@@ -20,2 +20,16 @@
 describe('useSearch', () => {
+  it('debounces rapid input', () => {
+    const hook = mountSearch('a');
+    hook.update('atlas');
+    vi.advanceTimersByTime(300);
+    expect(search).toHaveBeenCalledTimes(1);
+  });
+
+  it('aborts on unmount', () => {
+    const hook = mountSearch('atlas');
+    vi.advanceTimersByTime(300);
+    const signal = search.mock.calls[0][1];
+    hook.unmount();
+    expect(signal.aborted).toBe(true);
+  });
 });
)");
}
