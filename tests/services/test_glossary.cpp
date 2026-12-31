#include "storage/sqliteglossary.h"
#include "storage/glossaryfile.h"
#include "core/application/glossaryservice.h"
#include "storage/appsettings.h"
#include "services/providers.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include <QJsonArray>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QScopeGuard>
#include <QtTest>

namespace {
Settings config()
{
    Settings result;
    result.translator = result.dictionary = "openai-responses";
    result.apiKeys["OPENAI_API_KEY"] = "test-key";
    result.apiKeys["DEEPL_AUTH_KEY"] = "deepl-key";
    return result;
}

QByteArray response(const QString &name, QJsonObject args, bool stream = false)
{
    const QJsonObject call{{"type", "function_call"}, {"name", name}, {"status", "completed"},
        {"call_id", "call-1"}, {"arguments", QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))}};
    const QJsonObject reasoning{{"type", "reasoning"}, {"encrypted_content", "opaque"}};
    const QJsonObject root{{"status", "completed"}, {"output", QJsonArray{reasoning, call}},
                           {"usage", QJsonObject{{"total_tokens", 10}}}};
    if (!stream)
        return QJsonDocument(root).toJson();
    return "data: " + QJsonDocument(QJsonObject{{"type", "response.completed"}, {"response", root}})
        .toJson(QJsonDocument::Compact) + "\n\n";
}

QByteArray discovery(const QString &context)
{
    const QJsonObject term{{"term", "Eos"}, {"kind", "name"}, {"context", context}};
    return response("glossary", {{"terms", QJsonArray{term, term,
        QJsonObject{{"term", "invented"}, {"kind", "name"}, {"context", "not in the passage"}},
        QJsonObject{{"term", "Port"}, {"kind", "name"}, {"context", "known"}}}}}, true);
}

QByteArray deepLResponse(const QString &text)
{
    const QJsonArray translations{QJsonObject{{"text", text}}};
    return QJsonDocument(QJsonObject{{"translations", translations}}).toJson();
}
}

class GlossaryTests : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void cleanup() { QDir(AppSettings::directory()).removeRecursively(); }

    void shareAllLanguagesWithoutPrivateState()
    {
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        auto settings = config();
        glossary.configure(settings);
        QList<SharedTerm> rows;
        QVERIFY(!glossary.sharedTerms(rows));
        const QString name = "星海 🚀";
        const QString description = "舰船\nUse \"short\" names.";
        const QString rules = "换算为公制。\n使用 24 小时制。";
        QVERIFY(glossary.saveBook(0, name, description, 5, "private-model", "high", rules));
        const int original = glossary.snapshot().active.id;
        glossary.record("private selection: Nova", {{"Nova", "private summary"}});
        const int nova = glossary.snapshot().find("Nova")->id;
        QVERIFY(repository.resolve({original, description, settings.language, nova, "Nova", "新星"}));
        QVERIFY(glossary.saveTerm(0, "ship", "飞船"));
        glossary.record("Eos", {{"Eos", "pending summary"}});
        settings.language = "FR";
        glossary.configure(settings);
        QVERIFY(glossary.saveTerm(0, "ship", "vaisseau"));
        QVERIFY(glossary.sharedTerms(rows));
        QCOMPARE(rows.size(), 4);
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("分享 #1.json"));
        QVERIFY(GlossaryFile::write(url, glossary.snapshot().active, rows).isEmpty());
        QFile file(url.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes = file.readAll();
        QVERIFY(!bytes.contains("private") && !bytes.contains("summary") && !bytes.contains("high"));
        const auto root = QJsonDocument::fromJson(bytes).object();
        QCOMPARE(root.keys(), (QStringList{"description", "format", "name", "rules", "terms", "threshold", "version"}));
        QCOMPARE(root["terms"][0].toObject().keys(), (QStringList{"automatic", "language", "source", "translation"}));
        const auto imported = GlossaryFile::read(url);
        QVERIFY(imported);
        QCOMPARE(imported->name, name);
        QCOMPARE(imported->description, description);
        QCOMPARE(imported->rules, rules);
        QCOMPARE(imported->threshold, 5);
        const auto suggested = glossary.availableName(imported->name);
        QCOMPARE(suggested, name + " (2)");
        QVERIFY(glossary.saveBook(0, suggested, imported->description, imported->threshold, {}, {},
                                  imported->rules, imported->terms));
        QCOMPARE(glossary.availableName(name), name + " (3)");
        QCOMPARE(glossary.lookup("ships").matches.first().rendering(), "vaisseau");
        QVERIFY(glossary.snapshot().active.models.isEmpty());
        QVERIFY(glossary.snapshot().active.reasoningEfforts.isEmpty());
        settings.language = "ZH-HANS";
        glossary.configure(settings);
        QCOMPARE(glossary.snapshot().entries().size(), 3);
        QCOMPARE(glossary.lookup("five miles").rules, rules);
        QVERIFY(glossary.snapshot().find("Nova")->automatic);
        QVERIFY(!glossary.snapshot().find("ship")->automatic);
        QCOMPARE(glossary.lookup("ships").matches.first().rendering(), "飞船");
        QVERIFY(glossary.snapshot().find("Eos")->translation.isEmpty());
        for (const auto &entry : glossary.snapshot().entries())
            QCOMPARE(entry.contextCount, 0);
        QVERIFY(glossary.activate(original));
        QCOMPARE(glossary.contexts(nova), QStringList{"private summary"});
        QCOMPARE(glossary.snapshot().active.models.value(settings.translator), "private-model");
    }

    void invalidGlossaryFiles()
    {
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("terms.json"));
        QVERIFY(!GlossaryFile::read(url));
        QVERIFY(!GlossaryFile::read(QUrl("https://example.com/terms.json")));
        QVERIFY(!GlossaryFile::write(QUrl::fromLocalFile(dir.path()), {}, {}).isEmpty());
        QVERIFY(GlossaryFile::write(url, {0, "Book", {}, 2}, {}).isEmpty());
        const auto empty = GlossaryFile::read(url);
        QVERIFY(empty && empty->terms.isEmpty() && empty->rules.isEmpty());
        const auto invalid = [&](const QByteArray &bytes) {
            QFile file(url.toLocalFile());
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(bytes), bytes.size());
            file.close();
            QVERIFY(!GlossaryFile::read(url));
        };
        invalid("broken");
        QJsonObject root{{"format", "underlined.glossary"}, {"version", 3}, {"name", "Book"},
                         {"description", ""}, {"threshold", 2}, {"terms", QJsonArray{}}};
        invalid(QJsonDocument(root).toJson());
        root["version"] = 1;
        root["rules"] = QJsonArray{};
        invalid(QJsonDocument(root).toJson());
        root["rules"] = QString(2001, 'a');
        invalid(QJsonDocument(root).toJson());
        root.remove("rules");
        const QJsonObject term{{"language", "FR"}, {"source", "ship"}, {"translation", ""}};
        root["terms"] = QJsonArray{term, term};
        invalid(QJsonDocument(root).toJson());
        const QJsonObject badValues{{"language", ""}, {"source", "two\nlines"},
                                    {"translation", 123}, {"automatic", true}};
        for (auto it = badValues.begin(); it != badValues.end(); ++it) {
            auto row = term;
            row[it.key()] = it.value();
            root["terms"] = QJsonArray{row};
            invalid(QJsonDocument(root).toJson());
        }
        root["threshold"] = 21;
        root["terms"] = QJsonArray{term};
        invalid(QJsonDocument(root).toJson());
    }

    void importRollsBackOnDuplicate()
    {
        SqliteGlossary repository;
        GlossarySnapshot state;
        QVERIFY(repository.load(state, "FR"));
        QVERIFY(repository.saveBook({0, "Original", {}, 3}));
        const SharedTerm row{"FR", "ship", "navire"};
        QVERIFY(!repository.saveBook({0, "Other", {}, 2}, {row, row}));
        QVERIFY(repository.load(state, "FR"));
        QCOMPARE(state.books.size(), 1);
        QCOMPARE(state.active.name, "Original");
        QVERIFY(!repository.saveBook(state.active, {row}));
        QVERIFY(state.entries().isEmpty());
    }

    void schemaFailureRollsBackAndCanRetry()
    {
        const auto connection = QStringLiteral("conflict");
        const auto cleanup = qScopeGuard([&] { QSqlDatabase::removeDatabase(connection); });
        const QDir dir(AppSettings::directory());
        QVERIFY(dir.mkpath("."));
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(dir.filePath("glossaries.sqlite"));
        QVERIFY(db.open());
        QSqlQuery sql(db);
        // Force the final CREATE TABLE to fail after the other tables were created.
        QVERIFY(sql.exec("CREATE VIEW glossary_models AS SELECT 1"));
        GlossarySnapshot state;
        state.active.id = 1;
        state.setEntries({{1, "boat", "bateau"}});
        SqliteGlossary repository;
        QVERIFY(!repository.load(state, "FR"));
        QVERIFY(!state.effective("boats"));
        QVERIFY(state.entries().isEmpty());
        QVERIFY(!db.tables().contains("books"));
        QVERIFY(sql.exec("PRAGMA user_version") && sql.next());
        QCOMPARE(sql.value(0).toInt(), 0);
        sql.finish();
        QVERIFY(sql.exec("DROP VIEW glossary_models"));
        QVERIFY(repository.load(state, "FR"));
        QVERIFY(sql.exec("PRAGMA user_version") && sql.next());
        QCOMPARE(sql.value(0).toInt(), 4);
    }

    void migrateModelOnlyBooks()
    {
        const auto connection = QStringLiteral("versionOne");
        const auto cleanup = qScopeGuard([&] { QSqlDatabase::removeDatabase(connection); });
        const QDir dir(AppSettings::directory());
        QVERIFY(dir.mkpath("."));
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(dir.filePath("glossaries.sqlite"));
        QVERIFY(db.open());
        QSqlQuery sql(db);
        QVERIFY(sql.exec("CREATE TABLE books (id INTEGER PRIMARY KEY,name TEXT,description TEXT,threshold INT,active INT)"));
        QVERIFY(sql.exec("INSERT INTO books VALUES(1,'Project','Domain',2,1)"));
        QVERIFY(sql.exec("CREATE TABLE terms (id INTEGER PRIMARY KEY,book INT,language TEXT,source TEXT,"
                         "translation TEXT,automatic INT)"));
        QVERIFY(sql.exec("CREATE TABLE contexts (term INT,summary TEXT)"));
        QVERIFY(sql.exec("CREATE TABLE glossary_models (book_id INT, provider_id TEXT, model TEXT,"
                         "PRIMARY KEY(book_id,provider_id))"));
        QVERIFY(sql.exec("INSERT INTO glossary_models VALUES(1,'openai-responses','existing')"));
        QVERIFY(sql.exec("PRAGMA user_version=1"));
        GlossarySnapshot state;
        {
            SqliteGlossary repository;
            QVERIFY(repository.load(state, "FR"));
            QCOMPARE(state.active.models.value("openai-responses"), "existing");
            QVERIFY(state.active.reasoningEfforts.isEmpty());
            QVERIFY(repository.saveBook({1, "Project", "Domain", 2, {{"openai-responses", ""}},
                                         {{"openai-responses", "high"}}}));
        }
        SqliteGlossary reopened;
        QVERIFY(reopened.load(state, "FR"));
        QVERIFY(state.active.models.isEmpty());
        QCOMPARE(state.active.reasoningEfforts.value("openai-responses"), "high");
        QVERIFY(sql.exec("PRAGMA user_version") && sql.next());
        QCOMPARE(sql.value(0).toInt(), 4);
    }

    void migrateAndReuseEvidence_data()
    {
        QTest::addColumn<int>("version");
        QTest::newRow("without senses") << 2;
        QTest::newRow("with senses") << 3;
    }

    void migrateAndReuseEvidence()
    {
        QFETCH(int, version);
        const auto connection = QStringLiteral("versionTwo");
        const auto cleanup = qScopeGuard([&] { QSqlDatabase::removeDatabase(connection); });
        const QDir dir(AppSettings::directory());
        QVERIFY(dir.mkpath("."));
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(dir.filePath("glossaries.sqlite"));
        QVERIFY(db.open());
        QSqlQuery sql(db);
        QVERIFY(sql.exec("CREATE TABLE books (id INTEGER PRIMARY KEY,name TEXT,description TEXT,threshold INT,active INT)"));
        QVERIFY(sql.exec("INSERT INTO books VALUES(1,'Raw','',3,0),(2,'Edited','',3,1)"));
        QVERIFY(sql.exec("CREATE TABLE glossary_models (book_id INT,provider_id TEXT,model TEXT,reasoning_effort TEXT,"
                         "PRIMARY KEY(book_id,provider_id))"));
        QVERIFY(sql.exec("INSERT INTO glossary_models VALUES(2,'openai-responses','editor','low')"));
        QVERIFY(sql.exec("CREATE TABLE terms (id INTEGER PRIMARY KEY,book INT,language TEXT,source TEXT,"
                         "translation TEXT,automatic INT,UNIQUE(book,language,source))"));
        QVERIFY(sql.exec("INSERT INTO terms VALUES(1,1,'ZH-HANS','handler','驭龙官',1),"
                         "(2,1,'ZH-HANS','handlers','',0),(3,1,'FR','handler','驭龙官',0),"
                         "(4,2,'ZH-HANS','handlers','驭龙官',0),(5,2,'ZH-HANS','bank','银行',0),"
                         "(6,1,'ZH-HANS','bank','河岸',1),(7,2,'ZH-HANS','port','港口',1),"
                         "(8,1,'ZH-HANS','port','港口',0),(9,2,'ZH-HANS','Nova','',0)"));
        QVERIFY(sql.exec("CREATE TABLE contexts (term INT,fingerprint BLOB,summary TEXT,UNIQUE(term,fingerprint))"));
        QVERIFY(sql.exec("INSERT INTO contexts VALUES(1,X'00','dragon officer'),(1,X'01','dragon crew'),"
                         "(3,X'02','wrong language'),(6,X'03','wrong sense'),(7,X'04','existing'),"
                         "(8,X'05','other port'),(9,X'06','pending')"));
        if (version == 3)
            QVERIFY(sql.exec("ALTER TABLE terms ADD COLUMN sense_data TEXT NOT NULL DEFAULT ''"));
        QVERIFY(sql.exec(QString("PRAGMA user_version=%1").arg(version)));
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        const auto settings = config();
        {
            SqliteGlossary repository;
            GlossaryService glossary(factory, repository);
            glossary.configure(settings);
            QCOMPARE(glossary.snapshot().active.id, 2);
            QCOMPARE(glossary.snapshot().active.reasoningEfforts.value(settings.translator), "low");
            QVERIFY(glossary.contexts(4).isEmpty());
            QCOMPARE(glossary.contexts(9), QStringList{"pending"});
            QVERIFY(glossary.lookup("handler").examples.isEmpty());
            QVERIFY(glossary.snapshot().active.rules.isEmpty());
            QVERIFY(!glossary.saveBook(2, "Edited", {}, 3, "editor", "low", {}, {}, 2));
            for (int n = 0; n < 2; ++n)
                QVERIFY(glossary.saveBook(2, "Edited", {}, 3, "editor", "low", " Use metric. ", {}, 1));
            QCOMPARE(glossary.contexts(4), (QStringList{"dragon officer", "dragon crew"}));
            QVERIFY(glossary.contexts(5).isEmpty());
            QCOMPARE(glossary.contexts(7), QStringList{"existing"});
            QCOMPARE(glossary.lookup("handler handlers Nova").examples,
                     (QMap<QString, QString>{{"handlers", "dragon officer"}}));
        }
        SqliteGlossary reopened;
        GlossarySnapshot state;
        QVERIFY(reopened.load(state, "ZH-HANS"));
        QCOMPARE(state.active.rules, "Use metric.");
        QCOMPARE(state.find("handlers")->id, 4);
        QVERIFY(!state.find("handlers")->automatic);
        QCOMPARE(state.find("handlers")->contextCount, 2);
        QCOMPARE(reopened.contexts(1, "ZH-HANS", 1), (QStringList{"dragon officer", "dragon crew"}));
        QVERIFY(sql.exec("PRAGMA user_version") && sql.next());
        QCOMPARE(sql.value(0).toInt(), 4);
    }

    void sensesSurviveResolutionEditingAndSharing()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        glossary.configure(config());
        QVERIFY(glossary.saveBook(0, "River", {}, 2, {}));
        glossary.record("a bank loan", {{"bank", "finance"}});
        glossary.record("river bank", {{"bank", "land beside water"}});
        QTRY_VERIFY(glossary.resolving());
        const int id = glossary.resolving();
        const TermUsage usage{"金融机构", {{"河流边缘", "河岸"}}};
        auto args = usage.toJson();
        args.insert("translation", "银行");
        network.reply->respond(response("write_glossary", args));
        const auto *entry = glossary.snapshot().find("bank");
        QVERIFY(entry && entry->automatic && entry->usage == usage);
        QCOMPARE(entry->contextCount, 2);
        QVERIFY(glossary.lookup("banks").examples.isEmpty());
        QVERIFY(!glossary.saveTerm(id, "bank", "银行", {"机构", {{"岸边", "银行"}}}));
        QVERIFY(!glossary.saveTerm(id, "bank", {}, usage));
        const TermUsage manual{"金融机构", {{"河流边缘", "河岸"}, {"湖边", "湖岸"}}};
        QVERIFY(glossary.saveTerm(id, "bank", "银行", manual));
        QCOMPARE(glossary.contexts(id).size(), 2);
        QList<SharedTerm> rows;
        QVERIFY(glossary.sharedTerms(rows));
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("senses.json"));
        QVERIFY(GlossaryFile::write(url, glossary.snapshot().active, rows).isEmpty());
        QFile file(url.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("land beside water"));
        const auto imported = GlossaryFile::read(url);
        QVERIFY(imported && imported->terms.first().usage == manual);
        QVERIFY(glossary.saveBook(0, "Copy", {}, 3, {}, {}, imported->rules, imported->terms));
        QVERIFY(glossary.lookup("banks").matches.first().usage == manual);
        QCOMPARE(glossary.snapshot().find("bank")->contextCount, 0);
    }

    void migrateLegacyBooks()
    {
        const auto connection = QStringLiteral("legacy");
        const auto cleanup = qScopeGuard([&] { QSqlDatabase::removeDatabase(connection); });
        const QDir dir(AppSettings::directory());
        QVERIFY(dir.mkpath("."));
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(dir.filePath("glossaries.sqlite"));
        QVERIFY(db.open());
        QSqlQuery sql(db);
        QVERIFY(sql.exec("CREATE TABLE books (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                         "name TEXT NOT NULL UNIQUE, description TEXT NOT NULL, threshold INTEGER NOT NULL,"
                         "api_model TEXT NOT NULL DEFAULT '', chat_model TEXT NOT NULL DEFAULT '', active INTEGER DEFAULT 0)"));
        QVERIFY(sql.exec("INSERT INTO books VALUES (7,'A','first',2,'api-a','chat-a',1),"
                         "(9,'B','second',3,'api-b','',0)"));
        QVERIFY(sql.exec("CREATE TABLE terms (id INTEGER PRIMARY KEY, book INTEGER REFERENCES books ON DELETE CASCADE,"
                         "language TEXT, source TEXT, translation TEXT, automatic INTEGER)"));
        QVERIFY(sql.exec("INSERT INTO terms VALUES(4,7,'FR','Eos','',0)"));
        QVERIFY(sql.exec("CREATE TABLE contexts (term INTEGER REFERENCES terms ON DELETE CASCADE,"
                         "fingerprint BLOB, summary TEXT)"));
        QVERIFY(sql.exec("INSERT INTO contexts VALUES(4,X'CAFE','a ship')"));

        GlossarySnapshot state;
        {
            SqliteGlossary repository;
            QVERIFY(repository.load(state, "FR"));
            QCOMPARE(state.active.id, 7);
            QCOMPARE(state.active.models.value("openai-responses"), "api-a");
            QCOMPARE(state.active.models.value("chatgpt"), "chat-a");
            QCOMPARE(state.active.models.size(), 2);
            QCOMPARE(repository.contexts(7, "FR", 4), QStringList{"a ship"});
            QVERIFY(repository.saveBook({7, "A", "first", 2, {{"openai-responses", {}}}}));
            QVERIFY(repository.activate(9));
            QVERIFY(repository.load(state, "FR"));
            QCOMPARE(state.active.models.size(), 1);
            QCOMPARE(state.active.models.value("openai-responses"), "api-b");
            QVERIFY(repository.activate(7));
        }
        {
            SqliteGlossary reopened;
            QVERIFY(reopened.load(state, "FR"));
            QVERIFY(!state.active.models.contains("openai-responses"));
            QCOMPARE(state.active.models.value("chatgpt"), "chat-a");
            QCOMPARE(reopened.contexts(7, "FR", 4), QStringList{"a ship"});
            QVERIFY(reopened.removeBook(7));
        }
        QVERIFY(sql.exec("SELECT book_id,provider_id,model FROM glossary_models"));
        QVERIFY(sql.next());
        QCOMPARE(sql.value(0).toInt(), 9);
        QCOMPARE(sql.value(1).toString(), "openai-responses");
        QCOMPARE(sql.value(2).toString(), "api-b");
        QVERIFY(!sql.next());
    }

    void providerModelIsolation()
    {
        ApiFactory factory;
        QList<InferenceInput> inputs;
        const auto infer = [&](const InferenceInput &input) {
            inputs.append(input);
            return std::unique_ptr<Requester>(new FakeRequester);
        };
        QVERIFY(factory.addInference({"openai-responses", "First"}, infer));
        QVERIFY(factory.addInference({"custom", "Custom"}, infer));
        QVERIFY(factory.addInference({"discovery", "Discovery"}, infer,
                                    Capability::Translation | Capability::GlossaryDiscovery));
        auto settings = config();
        settings.model = "normal-model";
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "A", "Voyage", 1, "first-editor", "high"));
        const int id = glossary.snapshot().active.id;
        settings.translator = "custom";
        glossary.configure(settings);
        glossary.record("Eos", {{"Eos", "a ship"}});
        QTRY_COMPARE(inputs.size(), 1);
        QCOMPARE(inputs.last().model, "normal-model");
        QVERIFY(inputs.last().reasoningEffort.isEmpty());
        QCOMPARE(inputs.last().task, InferenceTask::Glossary);
        QVERIFY(glossary.saveBook(id, "A", "Voyage", 1, " custom-editor ", "none"));
        QTRY_COMPARE(inputs.size(), 2);
        QCOMPARE(inputs.last().model, "custom-editor");
        QCOMPARE(inputs.last().reasoningEffort, "none");
        settings.translator = "openai-responses";
        glossary.configure(settings);
        glossary.retry();
        QTRY_COMPARE(inputs.size(), 3);
        QCOMPARE(inputs.last().model, "first-editor");
        QCOMPARE(inputs.last().reasoningEffort, "high");
        settings.translator = "discovery";
        glossary.configure(settings);
        QVERIFY(glossary.canDiscover() && !glossary.canResolve());
        QVERIFY(glossary.saveBook(id, "A", "Voyage", 1, "ignored"));
        glossary.record("Nova", {{"Nova", "another ship"}});
        glossary.retry();
        QCoreApplication::processEvents();
        QCOMPARE(inputs.size(), 3);
        QVERIFY(glossary.snapshot().find("Nova"));
        QVERIFY(!glossary.snapshot().active.models.contains("discovery"));
        settings.translator = "custom";
        glossary.configure(settings);
        QCOMPARE(glossary.snapshot().active.models.value("custom"), "custom-editor");
        QVERIFY(!glossary.saveBook(id, "A", "Voyage", 1, {}, "bogus"));
        QVERIFY(glossary.saveBook(id, "A", "Voyage", 1, {}, "default"));
        QTRY_COMPARE(inputs.size(), 4);
        QVERIFY(inputs.last().reasoningEffort.isEmpty());
        QCOMPARE(inputs.last().model, "normal-model");
        QCOMPARE(glossary.snapshot().active.models.value("openai-responses"), "first-editor");
    }

    void sharedContextsAndBoundedReferences()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        FakeCapture capture;
        Session session(capture, factory, &glossary);
        auto settings = config();
        settings.reasoningEfforts[settings.translator] = "low";
        settings.translationPolicy.strategy = "innovator";
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Game", "Fantasy", 2, {}, "high"));
        QVERIFY(glossary.saveTerm(0, "Eos", "曙光"));
        QVERIFY(glossary.saveTerm(0, "unrelated", "private"));
        QVERIFY(glossary.saveTerm(0, "mana shard", "魔力碎片"));
        const auto translate = [&](const QString &text, const QJsonArray &terms, const QString &translation) {
            session.begin(CaptureMode::Text, settings);
            capture.select(text);
            QCOMPARE(QJsonDocument::fromJson(network.body)["reasoning"]["effort"].toString(), "low");
            network.reply->respond(response("glossary", {{"terms", terms}}));
            QCOMPARE(QJsonDocument::fromJson(network.body)["reasoning"]["effort"].toString(), "low");
            network.reply->respond(response("write_translation", {{"translation", translation}}));
        };
        translate("two mana crystals power Eos", {QJsonObject{{"term", "mana crystal"}, {"kind", "term"}, {"context", "powers Eos"}}},
                  "两颗魔力水晶为曙光供能");
        const auto *term = glossary.snapshot().find("mana crystals");
        QVERIFY(term);
        const auto id = term->id;
        QVERIFY(glossary.saveTerm(0, "mana", "魔力"));
        translate("a mana crystal and three mana crystals",
                  {QJsonObject{{"term", "mana crystal"}, {"kind", "term"}, {"context", "energy source"}},
                   QJsonObject{{"term", "mana crystals"}, {"kind", "term"}, {"context", "duplicate"}}},
                  "一颗魔力水晶和三颗魔力水晶");
        QCOMPARE(glossary.contexts(id), (QStringList{"powers Eos", "energy source"}));
        QVERIFY(!glossary.snapshot().find("mana crystal"));
        QTRY_COMPARE(QJsonDocument::fromJson(network.body)["tools"][0]["name"].toString(), "write_glossary");
        const auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["reasoning"]["effort"].toString(), "high");
        QCOMPARE(body["model"].toString(), factory.catalog().find(View::Translation, settings.translator)->defaultModel);
        auto prompt = QJsonDocument::fromJson(body["input"].toString().toUtf8());
        QCOMPARE(prompt["references"]["mana"].toString(), "魔力");
        QCOMPARE(prompt["references"]["mana shard"].toString(), "魔力碎片");
        QCOMPARE(prompt["references"]["Eos"].toString(), "曙光");
        QVERIFY(!network.body.contains("private") && !network.body.contains("unrelated"));
        network.reply->respond(response("write_glossary", {{"translation", "魔力水晶"}}));
        translate("a mana crystal and two mana crystals", {}, "一颗魔力水晶和两颗魔力水晶");
        QCOMPARE(glossary.contexts(id).size(), 2);
        const auto matches = glossary.lookup("mana crystal and mana crystals").matches;
        QCOMPARE(matches.size(), 2);
        QCOMPARE(matches.first().rendering(), "魔力水晶");
        QCOMPARE(matches.last().rendering(), "魔力水晶");
    }

    void pendingFormsShareOneRow()
    {
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        glossary.configure(config());
        QVERIFY(glossary.saveBook(0, "Book", {}, 5, {}));
        glossary.record("a widget and two widgets", {{"widget", "first"}, {"widgets", "duplicate"}});
        glossary.record("three widgets", {{"widgets", "second"}});
        glossary.record("widget’s lid", {{"widget’s", "third"}});
        QCOMPARE(glossary.snapshot().entries().size(), 1);
        const auto &term = glossary.snapshot().entries().first();
        QCOMPARE(term.source, "widget");
        QCOMPARE(glossary.contexts(term.id), (QStringList{"first", "second", "third"}));
    }

    void persistenceAndIsolation()
    {
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        auto settings = config();
        int first = 0;
        {
            SqliteGlossary repository;
            GlossaryService glossary(factory, repository);
            glossary.configure(settings);
            QVERIFY(!glossary.lookup("foo").enabled);
            QVERIFY(glossary.saveBook(0, "Game", "Keep names", 3, "editor", {}, "Use metric."));
            first = glossary.snapshot().active.id;
            QVERIFY(first);
            QVERIFY(!glossary.saveBook(first, "Game", "Keep names", 3, "editor", {}, QString(2001, 'a')));
            QCOMPARE(glossary.lookup("a mile").rules, "Use metric.");
            QVERIFY(glossary.saveTerm(0, "Nova", "诺瓦"));
            QVERIFY(!glossary.saveTerm(0, " Nova ", "duplicate"));
            QVERIFY(glossary.saveTerm(0, "Nova Prime", "新星城"));
            QVERIFY(glossary.saveTerm(0, "新星", "Nova"));
            const auto matches = glossary.lookup("Nova Prime, SuperNova, Nova. 到新星城").matches;
            QCOMPARE(matches.size(), 3);
            QCOMPARE(matches[0].rendering(), "新星城");
            QCOMPARE(matches[1].rendering(), "诺瓦");
            QCOMPARE(matches[2].rendering(), "Nova");
            QVERIFY(glossary.saveBook(0, "Space", {}, 2, {}));
            QVERIFY(glossary.lookup("Nova").matches.isEmpty());
            QVERIFY(glossary.saveTerm(0, "Nova", "新星"));
            QVERIFY(glossary.activate(first));
            QCOMPARE(glossary.lookup("Nova").matches.first().rendering(), "诺瓦");
            QVERIFY(glossary.activate(0));
            QVERIFY(!glossary.lookup("Nova").enabled);
            QVERIFY(glossary.lookup("a mile").rules.isEmpty());
            QVERIFY(glossary.activate(first));
        }
        SqliteGlossary repository;
        GlossaryService restored(factory, repository);
        restored.configure(settings);
        QCOMPARE(restored.snapshot().active.models.value("openai-responses"), "editor");
        QCOMPARE(restored.lookup("Nova").description, "Keep names");
        QCOMPARE(restored.lookup("a mile").rules, "Use metric.");
        QVERIFY(restored.saveBook(first, "Game", "Keep names", 3, "editor", {}, "  "));
        QVERIFY(restored.lookup("a mile").rules.isEmpty());
        settings.language = "FR";
        restored.configure(settings);
        QVERIFY(restored.lookup("Nova").matches.isEmpty());
        QVERIFY(restored.saveTerm(0, "Nova", "French"));
        settings.translator = "bergamot";
        factory.features = Capability::Translation | Capability::Offline;
        restored.configure(settings);
        QCOMPARE(restored.lookup("Nova").matches.first().rendering(), "诺瓦");
        restored.record("Nova was here", {{"here", "Place"}});
        QVERIFY(!restored.snapshot().find("here"));
        QVERIFY(restored.removeBook(first));
        QVERIFY(!restored.lookup("Nova").enabled);
        QCOMPARE(restored.snapshot().books.size(), 1);
    }

    void storageGuardsStaleResolution()
    {
        SqliteGlossary repository;
        GlossarySnapshot state;
        QVERIFY(repository.load(state, "FR"));
        QVERIFY(repository.saveBook({0, "Book", "old", 1}));
        QVERIFY(repository.load(state, "FR"));
        const auto book = state.active.id;
        QVERIFY(repository.saveTerm(book, "FR", {0, "Eos", {}}, false));
        QVERIFY(repository.load(state, "FR"));
        QCOMPARE(state.entries().size(), 1);
        const auto id = state.entries().first().id;
        TermResolution stale{book, "old", "FR", id, "Eos", "late"};
        QVERIFY(repository.saveBook({book, "Book", "new", 1}));
        QVERIFY(repository.resolve(stale));
        QVERIFY(repository.load(state, "FR"));
        QVERIFY(state.entries().first().translation.isEmpty());
        stale.description = "new";
        QVERIFY(repository.saveTerm(book, "FR", {id, "Eos", "manual"}, false));
        QVERIFY(repository.resolve(stale));
        QVERIFY(repository.load(state, "FR"));
        QCOMPARE(state.entries().first().translation, "manual");
        QVERIFY(!state.entries().first().automatic);
    }

    void queuedWorkAndEdits()
    {
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        const auto settings = config();
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "A", "old", 2, {}));
        const auto first = glossary.snapshot().active.id;
        glossary.record("Eos", {{"Eos", "a ship"}});
        QVERIFY(glossary.snapshot().find("Eos"));
        const auto term = glossary.snapshot().find("Eos")->id;
        QVERIFY(glossary.saveBook(0, "B", "separate", 1, {}));
        glossary.record("Nova", {{"Nova", "pilot"}});
        QVERIFY(glossary.activate(first));
        QCoreApplication::processEvents();
        QVERIFY(factory.calls.isEmpty());
        QCOMPARE(glossary.contexts(term), QStringList{"a ship"});
        QVERIFY(glossary.saveBook(first, "A", "new", 1, {}));
        QTRY_COMPARE(factory.calls.size(), 1);
        QVERIFY(factory.calls.first().resolution);
        QCOMPARE(factory.calls.first().resolution->description, "new");
        QVERIFY(glossary.saveTerm(term, "Eos", "my translation"));
        QVERIFY(!factory.current);
        QCoreApplication::processEvents();
        QCOMPARE(factory.calls.size(), 1);
        QVERIFY(glossary.saveTerm(term, "Eos", {}));
        QVERIFY(glossary.contexts(term).isEmpty());
        glossary.record("Eos again", {{"Eos", "fresh start"}});
        QVERIFY(glossary.removeTerm(term));
        QCoreApplication::processEvents();
        QCOMPARE(factory.calls.size(), 1);
        QVERIFY(glossary.contexts(term).isEmpty());
    }

    void learningLoop()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        const auto settings = config();
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Voyage", "Greek myths", 2, "editor-model", {}, "Use metric."));
        QVERIFY(glossary.saveTerm(0, "Port", "港口"));
        QVERIFY(glossary.saveTerm(0, "Unrelated", "private"));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        QSignalSpy measured(&session, &Session::measured);
        QSignalSpy translated(&session, &Session::translated);
        const auto begin = [&](const QString &text, const QString &summary) {
            session.begin(CaptureMode::Text, settings);
            capture.select(text);
            auto body = QJsonDocument::fromJson(network.body);
            QCOMPARE(body["tools"][0]["name"].toString(), "glossary");
            QCOMPARE(body["tools"].toArray().size(), 1);
            QVERIFY(body["input"].toString().contains("Greek myths"));
            QVERIFY(!network.body.contains("Use metric."));
            QVERIFY(!network.body.contains("Unrelated"));
            auto *initial = network.reply;
            initial->chunk("data: {\"type\":\"response.output_text.delta\",\"delta\":\"private\"}\n\n");
            QVERIFY(last.state == ResultState::Waiting);
            initial->chunk(discovery(summary));
            QVERIFY(network.reply != initial);
            body = QJsonDocument::fromJson(network.body);
            QCOMPARE(body["tools"][0]["name"].toString(), "write_translation");
            QCOMPARE(body["tools"][1]["name"].toString(), "write_dictionary");
            QCOMPARE(body["input"][1]["encrypted_content"].toString(), "opaque");
            QCOMPARE(body["input"][3]["type"].toString(), "function_call_output");
            QCOMPARE(body["input"][3]["call_id"].toString(), "call-1");
            QVERIFY(body["input"][3]["output"].toString().contains("港口"));
            QVERIFY(body["input"][3]["output"].toString().contains("Use metric."));
            QVERIFY(body["instructions"].toString().contains("translation_rules"));
            QVERIFY(!body["input"][3]["output"].toString().contains("invented"));
        };
        const auto finish = [&] {
            network.reply->respond(response("write_translation", {{"translation", "Eos 在港口。"}}));
            QCOMPARE(last.content, "Eos 在港口。");
        };
        begin("Eos left Port", "dawn goddess");
        QVERIFY(!glossary.snapshot().find("Eos"));
        session.dismiss();
        QVERIFY(network.reply->aborted);
        QVERIFY(!glossary.snapshot().find("Eos"));
        begin("Eos left Port", "dawn goddess");
        finish();
        QCOMPARE(measured[0][0].value<RequestUsage>().tokens, 20);
        QCOMPARE(measured[0][0].value<RequestUsage>().requests, 2);
        QCOMPARE(measured[0][0].value<RequestUsage>().tokenReports, 2);
        QVERIFY(glossary.snapshot().find("Eos"));
        const int eosId = glossary.snapshot().find("Eos")->id;
        QCOMPARE(glossary.contexts(eosId), QStringList{"dawn goddess"});
        begin("Eos left Port", "same selection");
        finish();
        QCOMPARE(glossary.contexts(eosId).size(), 1);
        begin("Eos arrived at Port", "sister of Helios");
        auto *final = network.reply;
        finish();
        session.dismiss();
        QTRY_VERIFY(network.reply != final);
        const auto editor = QJsonDocument::fromJson(network.body);
        QCOMPARE(editor["model"].toString(), "editor-model");
        QCOMPARE(editor["tools"].toArray().size(), 1);
        QCOMPARE(editor["tools"][0]["name"].toString(), "write_glossary");
        const auto prompt = QJsonDocument::fromJson(editor["input"].toString().toUtf8());
        QCOMPARE(prompt["term"].toString(), "Eos");
        QCOMPARE(prompt["description"].toString(), "Greek myths");
        QVERIFY(!network.body.contains("Use metric."));
        QCOMPARE(prompt["contexts"].toArray(), (QJsonArray{"dawn goddess", "sister of Helios"}));
        QVERIFY(!network.body.contains("arrived") && !network.body.contains("Port"));
        network.reply->respond(response("write_glossary", {{"translation", "厄俄斯"}}));
        QCOMPARE(measured.size(), 4);
        QCOMPARE(translated.size(), 3);
        QVERIFY(glossary.snapshot().find("Eos"));
        QVERIFY(glossary.snapshot().find("Eos")->automatic);
        begin("Eos returns to Port", "should not be saved");
        QVERIFY(QJsonDocument::fromJson(network.body)["input"][3]["output"].toString().contains("厄俄斯"));
        network.reply->respond(response("write_translation", {{"translation", "厄俄斯回到港口。"}}));
        QCOMPARE(last.content, "厄俄斯回到港口。");
        QCOMPARE(glossary.contexts(eosId).size(), 2);
        QVERIFY(glossary.snapshot().find("Port"));
        QVERIFY(glossary.contexts(glossary.snapshot().find("Port")->id).isEmpty());
        QVERIFY(!glossary.snapshot().find("invented"));
        session.toggle();
        QCOMPARE(QJsonDocument::fromJson(network.body)["tools"][0]["name"].toString(), "write_dictionary");
        QVERIFY(!network.body.contains("Greek myths"));
    }

    void reviewCommitsOnlyConfirmedTranslation()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        FakeCapture capture;
        Session session(capture, factory, &glossary);
        auto settings = config();
        settings.translationPolicy.sequentialThinking = true;
        settings.translationPolicy.loopConfirm = true;
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Stars", {}, 3, {}));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation data) { last = data; });
        QSignalSpy measured(&session, &Session::measured);
        QSignalSpy translated(&session, &Session::translated);
        const auto body = [&] { return QJsonDocument::fromJson(network.body); };
        auto output = [&] {
            return QJsonDocument::fromJson(body()["input"].toArray().last()["output"].toString().toUtf8());
        };
        int turn = 0;
        auto send = [&](const QString &tool, QJsonObject args) {
            auto doc = QJsonDocument::fromJson(response(tool, args)).object();
            auto items = doc["output"].toArray();
            auto call = items.last().toObject();
            call["call_id"] = QStringLiteral("step-%1").arg(++turn);
            items[1] = call;
            doc["output"] = items;
            if (tool == "glossary")
                return network.reply->respond(QJsonDocument(doc).toJson());
            const QJsonObject event{{"type", "response.completed"}, {"response", doc}};
            network.reply->respond("data: " + QJsonDocument(event).toJson(QJsonDocument::Compact) + "\n\n");
        };
        const auto start = [&] {
            session.begin(CaptureMode::Text, settings);
            capture.select("Eos rises");
            send("glossary", {{"terms", QJsonArray{
                QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "star"}}}}});
            QVERIFY(last.progress.last().endsWith("glossary"));
            QVERIFY(last.content.isEmpty());
            QCOMPARE(body()["tools"][0]["name"].toString(), "sequential_thinking");
            network.reply->chunk("data: {\"type\":\"response.reasoning_summary_text.delta\",\"delta\":\"**Checking names**\"}\n\n");
            QCOMPARE(last.progress, QStringList{"result.thinking Checking names"});
            send("sequential_thinking", {{"thought", "Eos is a star"}, {"thoughtNumber", 1},
                                         {"totalThoughts", 2}, {"nextThoughtNeeded", true}});
            QCOMPARE(output()["thought"].toString(), "Eos is a star");
            QVERIFY(last.progress.last().endsWith("sequential_thinking"));
            QVERIFY(!last.progress.join(" ").contains("Eos"));
            const auto firstStep = last.progress.last();
            send("sequential_thinking", {{"thought", "Use 升起"}, {"thoughtNumber", 2},
                                         {"totalThoughts", 2}, {"nextThoughtNeeded", false}});
            QVERIFY(last.progress.last().endsWith("sequential_thinking") && last.progress.last() != firstStep);
            QCOMPARE(body()["tools"].toArray().size(), 1);
            QCOMPARE(body()["tools"][0]["name"].toString(), "write_translation");
            network.reply->chunk(R"(data: {"type":"response.output_item.added","output_index":1,"item":{"type":"function_call","name":"write_translation"}}

data: {"type":"response.function_call_arguments.delta","output_index":1,"delta":"{\"translation\":\"Eos"}

)");
            QVERIFY(last.state == ResultState::Preview);
            QCOMPARE(last.content, "Eos");
            send("write_translation", {{"translation", "Eos rises"}});
            QVERIFY(last.progress.last().endsWith("write_translation"));
            QCOMPARE(last.content, "Eos rises");
            QVERIFY(!last.progress.join(" ").contains("Eos"));
            QCOMPARE(output()["validation"].toString(), "untranslated_source");
            QCOMPARE(body()["tool_choice"].toString(), "required");
            QVERIFY(body()["parallel_tool_calls"].toBool() && !body()["store"].toBool());
            QCOMPARE(body()["input"].toArray().size(), 13);
            QVERIFY(last.state == ResultState::Preview && translated.isEmpty() && glossary.snapshot().entries().isEmpty());
        };
        start();
        const auto stale = output()["uuid"].toString();
        session.dismiss();
        QVERIFY(network.reply->aborted);
        QVERIFY(measured.isEmpty());
        turn = 0;
        start();
        const auto id = output()["uuid"].toString();
        QVERIFY(!id.isEmpty() && id != stale);
        send("view-uuid", {{"uuid", stale}});
        QCOMPARE(output()["error"].toString(), "unknown_uuid");
        QCOMPARE(last.content, "Eos rises");
        send("view-uuid", {{"uuid", id}});
        QCOMPARE(output()["translation"].toString(), "Eos rises");
        send("confirm-uuid", {{"uuid", id}});
        QVERIFY(output()["error"].isString());
        QVERIFY(last.progress.last().endsWith("confirm-uuid") && last.state == ResultState::Preview);
        QCOMPARE(last.content, "Eos rises");
        network.reply->chunk(R"(data: {"type":"response.reasoning_summary_text.delta","delta":"Checking tense"}

data: {"type":"response.output_item.added","output_index":1,"item":{"type":"function_call","name":"edit-uuid"}}

data: {"type":"response.function_call_arguments.delta","output_index":1,"delta":"{\"edits\":[{\"old\":\"rises\",\"new\":\"升"}

)");
        QCOMPARE(last.content, "Eos rises");
        QVERIFY(last.progress.last().endsWith("edit-uuid"));
        const auto editDraft = [&](const QString &uuid, const QString &before, const QString &after) {
            const QJsonObject edit{{"old", before}, {"new", after}, {"occurrence", 0}};
            send("edit-uuid", {{"uuid", uuid}, {"edits", QJsonArray{edit}}});
        };
        editDraft(id, "rises", "升起了。");
        QVERIFY(last.progress.last().endsWith("edit-uuid") && last.state == ResultState::Preview);
        QCOMPARE(last.content, "Eos 升起了。");
        const auto branch = output()["uuid"].toString();
        QCOMPARE(output()["validation"].toString(), "ok");
        editDraft(branch, "起", "起来");
        QCOMPARE(last.content, "Eos 升起来了。");
        send("view-uuid", {{"uuid", branch}});
        QCOMPARE(last.content, "Eos 升起来了。");
        editDraft(stale, "rises", "无效修改");
        QCOMPARE(output()["error"].toString(), "unknown_uuid");
        QCOMPARE(last.content, "Eos 升起来了。");
        QVERIFY(translated.isEmpty() && glossary.snapshot().entries().isEmpty());
        const auto history = body()["input"].toArray();
        QCOMPARE(history.size(), 1 + turn * 3);
        for (int i = 1; i <= turn; ++i) {
            QCOMPARE(history[3*i-2]["type"].toString(), "reasoning");
            QCOMPARE(history[3*i-1]["call_id"], history[3*i]["call_id"]);
            QCOMPARE(history[3*i]["call_id"].toString(), QStringLiteral("step-%1").arg(i));
        }
        send("confirm-uuid", {{"uuid", branch}});
        QCOMPARE(last.content, "Eos 升起了。");
        QVERIFY(last.progress.isEmpty() && last.state == ResultState::Complete && last.streamed);
        QCOMPARE(translated.count(), 1);
        QCOMPARE(measured.count(), 1);
        const auto usage = measured.first().first().value<RequestUsage>();
        QCOMPARE(usage.requests, turn);
        QCOMPARE(usage.tokens, 10 * turn);
        QCOMPARE(glossary.snapshot().entries().size(), 1);
        QCOMPARE(glossary.snapshot().entries().first().contextCount, 1);
        session.toggle();
        QCOMPARE(body()["tools"][0]["name"].toString(), "write_dictionary");
        QVERIFY(!network.body.contains("sequential_thinking"));
    }

    void readerCannotCreateTerms()
    {
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        auto settings = config();
        settings.translationPolicy.strategy = "reader";
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Book", {}, 3, {}));
        QVERIFY(glossary.saveTerm(0, "widget", {}));
        glossary.record("Eos has widgets", {{"widgets", "devices"}, {"Eos", "new name"}});
        QCOMPARE(glossary.snapshot().entries().size(), 1);
        QCOMPARE(glossary.snapshot().entries().first().contextCount, 1);
    }

    void discoveryIsAtomic()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        const auto settings = config();
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Voyage", {}, 2, {}));
        QSignalSpy measured(&session, &Session::measured);
        const auto valid = response("glossary", {{"terms", QJsonArray{
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "a goddess"}}}}});
        auto call = QJsonDocument::fromJson(valid)["output"][1].toObject();
        auto missingId = call;
        missingId.remove("call_id");
        for (const auto &items : {QJsonArray{missingId}, QJsonArray{call, call},
                                  QJsonArray{call, QJsonObject{{"type", "unknown"}}}}) {
            session.begin(CaptureMode::Text, settings);
            capture.select("Eos left");
            network.reply->respond(QJsonDocument(QJsonObject{{"status", "completed"}, {"output", items}}).toJson());
            QCOMPARE(measured.size(), 1);
            const auto usage = measured.takeFirst()[0].value<RequestUsage>();
            QVERIFY(usage.failed);
            QCOMPARE(usage.failureReason, "invalid_glossary_call");
            QVERIFY(!glossary.snapshot().find("Eos"));
        }

        session.begin(CaptureMode::Text, settings);
        capture.select("Eos left");
        network.reply->respond(valid);
        session.toggle();
        const QJsonObject sense{{"part_of_speech", ""}, {"definition", "dawn"},
                                {"example", ""}, {"example_translation", ""}};
        network.reply->respond(response("write_dictionary", {{"term", "Eos"}, {"pronunciation", ""},
                               {"senses", QJsonArray{sense}}, {"collocations", QJsonArray{}}}));
        QCOMPARE(measured.size(), 1);
        const auto usage = measured.takeFirst()[0].value<RequestUsage>();
        QVERIFY(!usage.failed && usage.dictionary);
        QCOMPARE(usage.requests, 2);
        QVERIFY(!glossary.snapshot().find("Eos"));
    }

    void malformedAndMissingTerms()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        const auto settings = config();
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Voyage", {}, 2, {}));
        QVERIFY(glossary.saveTerm(0, "left", "离开"));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        session.begin(CaptureMode::Text, settings);
        capture.select("Eos left");
        network.reply->respond(response("glossary", {{"terms", "bad"}}));
        QVERIFY(last.state == ResultState::Failed);
        session.begin(CaptureMode::Text, settings);
        capture.select("Eos left");
        network.reply->respond(discovery("a goddess"));
        const auto missing = response("write_translation", {{"translation", "她走了。"}});
        auto *first = network.reply;
        const auto initial = QJsonDocument::fromJson(network.body);
        QSignalSpy measured(&session, &Session::measured);
        const QJsonObject item{{"type", "function_call"}, {"name", "write_translation"}, {"id", "tr"},
                               {"arguments", "{\"translation\":\"wrong\"}"}};
        const QJsonObject added{{"type", "response.output_item.added"}, {"output_index", 0}, {"item", item}};
        first->chunk("data: " + QJsonDocument(added).toJson(QJsonDocument::Compact) + "\n\n");
        QVERIFY(last.state == ResultState::Preview);
        QCOMPARE(last.content, "wrong");
        first->respond(response("write_translation", {{"translation", "她走了。"}}, true));
        QVERIFY(network.reply != first);
        QVERIFY(last.state == ResultState::Waiting && last.content != "wrong");
        session.toggle();
        session.toggle();
        QVERIFY(last.state == ResultState::Waiting && last.content != "wrong");
        const auto corrected = QJsonDocument::fromJson(network.body);
        QCOMPARE(corrected["input"], initial["input"]);
        QCOMPARE(corrected["tools"], initial["tools"]);
        QVERIFY(corrected["instructions"] != initial["instructions"]);
        network.reply->respond(missing);
        QVERIFY(last.state == ResultState::Failed && last.retryable);
        QCOMPARE(measured.size(), 1);
        const auto usage = measured.first()[0].value<RequestUsage>();
        QCOMPARE(usage.requests, 3);
        QCOMPARE(usage.tokens, 30);
        QCOMPARE(usage.failureReason, "missing_glossary_terms");
        QVERIFY(!glossary.snapshot().find("Eos"));
        session.retry();
        network.reply->respond(discovery("a goddess"));
        network.reply->respond(response("write_translation", {{"translation", "Eos 离开了。"}}));
        QCOMPARE(last.content, "Eos 离开了。");
    }

    void humanWinsAndFailuresCanRetry()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        const auto settings = config();
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Game", {}, 1, {}));
        glossary.record("Nova and Eos", {{"Eos", "pilot"}, {"Nova", "ship"}});
        QTRY_VERIFY(network.reply);
        network.reply->fail(QNetworkReply::RemoteHostClosedError);
        QTRY_VERIFY(glossary.resolving());
        network.reply->respond(response("write_translation", {{"translation", "wrong tool"}}));
        QVERIFY(glossary.failed());
        QCOMPARE(glossary.resolving(), 0);
        glossary.retry();
        QTRY_VERIFY(glossary.resolving());
        auto *stale = network.reply;
        const auto id = glossary.resolving();
        const auto source = QJsonDocument::fromJson(QJsonDocument::fromJson(network.body)["input"]
                                                    .toString().toUtf8())["term"].toString();
        QVERIFY(glossary.saveTerm(id, source, "my choice"));
        QVERIFY(stale->aborted);
        stale->respond(response("write_glossary", {{"translation", "late"}}));
        QVERIFY(glossary.snapshot().find(source));
        QCOMPARE(glossary.snapshot().find(source)->translation, "my choice");
        QVERIFY(!glossary.snapshot().find(source)->automatic);
        QVERIFY(glossary.removeTerm(id));
        QVERIFY(!glossary.snapshot().find(source));
        glossary.retry();
        QTRY_VERIFY(glossary.resolving());
        auto *pending = network.reply;
        QVERIFY(glossary.activate(0));
        QVERIFY(pending->aborted);
    }

    void deepLProtectsTerms()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        auto settings = config();
        settings.translator = "deepl-free";
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Book", "private", 3, {}));
        QVERIFY(glossary.saveTerm(0, "Nova", "新星"));
        QVERIFY(glossary.saveTerm(0, "Eos", {}));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        session.begin(CaptureMode::Text, settings);
        capture.select("Nova & Eos");
        auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["tag_handling"].toString(), "xml");
        QVERIFY(body["text"][0].toString().contains("&amp;"));
        QVERIFY(!network.body.contains("private"));
        network.reply->respond(deepLResponse("<text><term id='1'>Eos</term> 和 <term id='0'>Nova</term></text>"));
        QCOMPARE(last.content, "Eos 和 新星");
        session.begin(CaptureMode::Text, settings);
        capture.select("Novas");
        QVERIFY(network.body.contains("tag_handling"));
        QVERIFY(QJsonDocument::fromJson(network.body)["text"][0].toString().contains(">Novas</term>"));
        session.begin(CaptureMode::Text, settings);
        capture.select("SuperNovas");
        QVERIFY(!network.body.contains("tag_handling"));
    }

    void deepLRecoversTerms_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("expected");
        QTest::newRow("fragment") << "看，<term id='1'>Eos</term> 和 <term id='0'>Novas</term>。"
                                  << "看，Eos 和 新星。";
        QTest::newRow("no-id") << "<text><term>Eos</term> 和 <term>Novas</term>。</text>" << "Eos 和 新星。";
        QTest::newRow("unwrapped") << "<text>诺瓦&amp;伊奥斯</text>" << "诺瓦&伊奥斯";
        QTest::newRow("partial") << "<text>伊奥斯和<term id='0'>Novas</term></text>" << "伊奥斯和新星";
        QTest::newRow("duplicate") << "<text><term id='0'>Novas</term>和<term id='0'>伊奥斯</term></text>"
                                   << "新星和伊奥斯";
        QTest::newRow("bad-id") << "<text><term id='42'>诺瓦</term>和<term>伊奥斯</term></text>" << "诺瓦和伊奥斯";
        QTest::newRow("broken") << "<text>看，<term id='0'>诺瓦</term> &amp; 伊奥斯" << "看，诺瓦 & 伊奥斯";
        QTest::newRow("literal-tags") << "<text>&lt;term&gt;和<term id='0'>Novas</term></text>" << "<term>和新星";
        QTest::newRow("document") << "<?xml version='1.0'?><text><term id='0'>Novas</term>和伊奥斯</text>"
                                   << "新星和伊奥斯";
        QTest::newRow("plain") << "诺瓦 & 伊奥斯" << "诺瓦 & 伊奥斯";
        QTest::newRow("already-rendered") << "看，Eos 和新星。" << "看，Eos 和新星。";
    }

    void deepLRecoversTerms()
    {
        QFETCH(QString, text);
        QFETCH(QString, expected);
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto settings = config();
        settings.translator = "deepl-pro";
        Lookup query{View::Translation, "See Novas and Eos.", settings};
        query.glossary = {true, {}, {{4, "Novas", "新星", "Nova"}, {14, "Eos", {}}}};
        auto request = factory.create(query);
        QVERIFY(request);
        QSignalSpy finished(request->get(), &Requester::finished);
        (*request)->start();
        auto *reply = network.reply;
        reply->respond(deepLResponse(text));
        QCOMPARE(network.reply, reply);
        QCOMPARE(finished.count(), 1);
        const auto result = finished.first().first().value<LookupResult>();
        if (!result)
            QFAIL(qPrintable(result.error()));
        QCOMPARE(result->translation, expected);
        QCOMPARE((*request)->usage().requests, 1);
    }

    void deepLReturnsUntaggedTranslationOnce()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        auto settings = config();
        settings.translator = "deepl-free";
        glossary.configure(settings);
        QVERIFY(glossary.saveBook(0, "Book", "private", 3, {}));
        QVERIFY(glossary.saveTerm(0, "Nova", "新星"));
        QVERIFY(glossary.saveTerm(0, "Eos", {}));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        QSignalSpy measured(&session, &Session::measured);
        QSignalSpy translated(&session, &Session::translated);
        const QString source = "Follow Novas\nthen Eos.";
        session.begin(CaptureMode::Text, settings);
        capture.select(source);
        const auto first = network.body;
        QVERIFY(first.contains("tag_handling"));
        auto *reply = network.reply;
        const auto dropped = deepLResponse("跟随诺瓦，然后是伊奥斯。");
        reply->respond(dropped);
        QCOMPARE(network.reply, reply);
        QVERIFY(last.state == ResultState::Complete && !last.retryable);
        QCOMPARE(last.content, "跟随诺瓦，然后是伊奥斯。");
        QCOMPARE(translated.count(), 1);
        QCOMPARE(measured.count(), 1);
        const auto usage = measured.first().first().value<RequestUsage>();
        QCOMPARE(usage.requests, 1);
        QCOMPARE(usage.sent, first.size());
        QCOMPARE(usage.received, dropped.size());
        QVERIFY(!usage.failed);
        session.begin(CaptureMode::Text, settings);
        capture.select(source);
        network.reply->respond(deepLResponse("<text/>"));
        QVERIFY(last.state == ResultState::Failed);
        QCOMPARE(last.content, qtTrId("error.noText"));
        session.begin(CaptureMode::Text, settings);
        capture.select(source);
        network.reply->respond(deepLResponse("<!DOCTYPE text [<!ENTITY x 'bad'>]><text>&x;</text>"));
        QVERIFY(last.state == ResultState::Failed);
        QCOMPARE(last.content, qtTrId("error.noText"));
        QCOMPARE(translated.count(), 1);
    }
};

QTEST_GUILESS_MAIN(GlossaryTests)
#include "test_glossary.moc"
