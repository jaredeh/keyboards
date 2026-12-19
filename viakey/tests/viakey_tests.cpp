#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "fake.h"
#include "theme.h"

static const QByteArray definition = R"({"name":"Fake","vendorId":"0x1234","productId":"0x5678",
 "matrix":{"rows":2,"cols":3},
 "layouts":{"keymap":[["0,0","0,1",{"w":2},"0,2\n\n\n\n\n\n\n\n\ne0"],[{"x":0.5},"1,0","1,1","1,2"]]},
 "customKeycodes":[{"shortName":"USB "}]})";

// Hands the backend a view of a keyboard the test still owns.
struct Link : Transport {
    FakeKeyboard *board;
    explicit Link(FakeKeyboard *b) : board(b) {}
    bool exchange(const QByteArray &q, QByteArray *r) override { return board->exchange(q, r); }
};

class ViakeyTests : public QObject {
    Q_OBJECT

    QTemporaryDir dir;
    FakeKeyboard board;

    std::unique_ptr<Backend> connected() {
        auto backend = std::make_unique<Backend>(dir.path(),
            [] { return QVector<HidDevice>{{"fake", 0x1234, 0x5678, 32}}; },
            [this](const HidDevice &, QString *) { return std::make_unique<Link>(&board); });
        QFile file(dir.filePath("in.json"));
        if (file.open(QIODevice::WriteOnly))
            file.write(definition);
        file.close();
        backend->importDefinition(file.fileName());
        return backend;
    }

private slots:
    void init() { board = FakeKeyboard(); }

    void parsesLayout() {
        Definition d;
        QString error;
        QVERIFY(Definition::parse(definition, &d, &error));
        QCOMPARE(d.keys.size(), 6);
        QCOMPARE(d.keys[2].w, 2.0);
        QCOMPARE(d.keys[2].encoder, 0);
        QCOMPARE(d.keys[3].x, 0.5);
        QVERIFY(!Definition::parse("{}", &d, &error));
    }

    void keycodesRoundTrip_data() {
        QTest::addColumn<int>("protocol");
        for (int p : {9, 11, 12})
            QTest::newRow(qPrintable(QString::number(p))) << p;
    }
    void keycodesRoundTrip() {
        QFETCH(int, protocol);
        const Keycodes codes(protocol, {{"USB", "USB"}});
        for (const char *text : {"KC_A", "MO(1)", "TG(2)", "LT(1,KC_SPC)", "MT(MOD_LCTL,KC_ESC)",
                                 "LCTL(KC_C)", "LCTL(LSFT(KC_V))", "RALT(KC_E)", "CUSTOM(0)", "RGB_TOG"}) {
            const auto code = codes.parse(text);
            QVERIFY2(code.has_value(), text);
            QCOMPARE(codes.name(*code), QString(text));
        }
        QVERIFY(!codes.parse("MO(99)"));
        QVERIFY(!codes.parse("nonsense"));
    }
    void keycodesMatchTheProtocol() {
        QCOMPARE(*Keycodes(12).parse("MO(1)"), quint16(0x5221));
        QCOMPARE(*Keycodes(9).parse("MO(1)"), quint16(0x5101));
    }

    void findsViaInterface() {
        QCOMPARE(viaReportSize(QByteArray::fromHex("0660ff0961a101096215002600ff95407508810209639540750891 02c0").trimmed()), 64);
        QCOMPARE(viaReportSize(QByteArray::fromHex("05010906a101c0")), 0);
    }

    void readsAndWritesKeys() {
        board.keys[1] = 0x04;
        auto backend = connected();
        QVERIFY(backend->connected());
        QCOMPARE(backend->keys()[1].toMap()["name"].toString(), QString("KC_A"));
        QVERIFY(backend->assignText(1, 0, "KC_B"));
        QCOMPARE(board.keys[1], quint16(0x05));
        backend->undo();
        QCOMPARE(board.keys[1], quint16(0x04));
        backend->redo();
        QCOMPARE(board.keys[1], quint16(0x05));
        backend->setLayer(1);
        QVERIFY(backend->assignText(2, 2, "KC_VOLU"));
        QCOMPARE(board.knob[3], quint16(0xA9));
    }

    void notesAWriteThatDidNotStick() {
        auto backend = connected();
        board.forgetsWrites = true;
        QVERIFY(!backend->assignText(0, 0, "KC_B"));
        QVERIFY(!backend->status().isEmpty());
    }

    void restoresABackup() {
        QDir(dir.filePath("backups")).removeRecursively();
        board.keys[0] = 0x04;
        auto backend = connected();
        const QDir backups(dir.filePath("backups"));
        const auto saved = backups.entryList({"*.json"}, QDir::Files);
        QCOMPARE(saved.size(), 1);
        QVERIFY(backend->assignText(0, 0, "KC_Z"));
        QString error;
        QVERIFY2(backend->restore(backups.filePath(saved[0]), &error), qPrintable(error));
        QCOMPARE(board.keys[0], quint16(0x04));
    }

    void testsSwitches() {
        for (int protocol : {11, 12}) {
            board.protocol = protocol;
            auto backend = connected();
            backend->setTesting(true);
            QVERIFY(backend->matrixTest());
            board.down = {4};
            QTRY_VERIFY(backend->pressed()[4].toBool());
            board.down = {};
            QTRY_VERIFY(!backend->pressed()[4].toBool());
            QVERIFY(backend->seen()[4].toBool());
            QVERIFY(!backend->assignText(0, 0, "KC_B"));
        }
    }

    void explainsHowToTypeAKey() {
        board.keys[0] = 0x5221;        // MO(1) on the first key of layer 0
        board.keys[6 + 1] = 0x46;      // PrtSc on the second key of layer 1
        auto backend = connected();
        const auto recipes = backend->recipes(0x46);
        QCOMPARE(recipes.size(), 1);
        QCOMPARE(recipes[0].toMap()["keys"].toList(), (QVariantList{0, 1}));
        QVERIFY(recipes[0].toMap()["text"].toString().startsWith("hold Fn, press"));
        QCOMPARE(backend->layerNames(), (QStringList{"Base", "Fn"}));
        QVERIFY(backend->typable().contains(0x46));
        QVERIFY(backend->recipes(0x47).isEmpty());
    }

    void ignoresUnreachableLayers() {
        board.keys[6 + 1] = 0x46; // nothing switches to layer 1
        auto backend = connected();
        QVERIFY(backend->recipes(0x46).isEmpty());
        QVERIFY(!backend->typable().contains(0x46));
    }

    void showsWhatTheComputerReceives() {
        auto backend = connected();
        backend->setTesting(true);
        backend->keyEvent(99 + 8, "Print", true);
        QVERIFY(backend->typed().contains(0x46));
        backend->keyEvent(99 + 8, "Print", false);
        QVERIFY(!backend->typed().contains(0x46));
        QVERIFY(backend->typedSeen().contains(0x46));
    }

    void testingShowsTheBaseLayer() {
        board.keys[0] = 0x04;     // A on the base layer
        board.keys[6] = 0x05;     // B on layer 1
        auto backend = connected();
        backend->setLayer(1);
        QCOMPARE(backend->keys()[0].toMap()["label"].toString(), QString("B"));
        backend->setTesting(true);
        QCOMPARE(backend->keys()[0].toMap()["label"].toString(), QString("A"));
    }

    void listsSpecialFunctions() {
        board.keys[0] = 0x5221;
        board.keys[6 + 1] = 0x7E00;  // the keyboard's own USB key
        board.keys[6 + 2] = 0x7E19;  // one the layout file does not list
        auto backend = connected();
        const auto specials = backend->specials();
        QStringList titles, how;
        for (const auto &entry : specials) {
            titles << entry.toMap()["title"].toString();
            how << entry.toMap()["how"].toString();
        }
        QVERIFY(titles.contains("USB"));
        QVERIFY(titles.contains("Key lights brighter"));
        QVERIFY(how.contains("not on any key"));
        QVERIFY(!titles.join(' ').contains("0x"));
        QVERIFY(how[0].startsWith("hold Fn, press"));
    }

    void namesTheAl80ScreenPowerKey() {
        Definition d;
        d.vendorId = 0x28E9;
        d.productId = 0x30AF;
        d.custom.resize(25);
        d.describeKnownBoard();
        const Keycodes codes(12, d.custom);
        QCOMPARE(codes.label(0x7E19), QString::fromUtf8("LCD ⏻"));
        QCOMPARE(codes.describe(0x7E19), QString("Screen on or off"));
    }

    void screenPacketsMatchTheVendorApp() {
        auto head = [](const screen::Step &s, int n) { return s.report.left(n).toHex(' '); };
        QCOMPARE(screen::crc16(QByteArray::fromHex("0b0000")), quint16(0x0200));
        const auto clock = screen::clockSteps(QDateTime(QDate(2026, 7, 1), QTime(6, 23, 9)));
        QCOMPARE(clock.size(), 18);
        QCOMPARE(head(clock[0], 14), QByteArray("40 00 00 07 f6 02 00 a5 5a 09 00 03 c3 e1"));
        QCOMPARE(head(clock[1], 10), QByteArray("41 00 00 03 6a 00 00 06 17 09"));
        QCOMPARE(clock[4].report.mid(7, 4), QByteArray::fromHex("1a030701"));

        const auto picture = screen::pictureSteps(QByteArray(30720, 0));
        QCOMPARE(picture.size(), 2 + 549 + 1);
        QCOMPARE(picture[0].pauseMs, 300);
        QCOMPARE(head(picture[0], 15), QByteArray("40 00 00 08 cf 02 00 a5 5a 10 00 01 c5 b1 01"));
        QCOMPARE(head(picture[1], 14), QByteArray("41 00 00 07 21 03 00 a5 5a 0c 78 00 c3 93"));
        QCOMPARE(head(picture.last(), 5), QByteArray("42 00 00 38 7a"));

        const auto gif = screen::gifSteps(QVector<QByteArray>(3, QByteArray(12288, 0)), 2, 12);
        QCOMPARE(gif[gif.size() - 3].report.mid(7, 9), QByteArray::fromHex("a55a12000204500203"));
        QCOMPARE(gif[gif.size() - 2].report.mid(7, 9), QByteArray::fromHex("a55a130002c401020c"));
    }

    void sendsToTheScreenInTheBackground() {
        QTemporaryDir config;
        QDir(config.path()).mkpath("definitions");
        QFile file(config.filePath("definitions/al80.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(definition).replace("0x1234", "0x28E9").replace("0x5678", "0x30AF"));
        file.close();
        Backend backend(config.path(), [] { return QVector<HidDevice>{{"fake", 0x28E9, 0x30AF, 64}}; },
            [this](const HidDevice &, QString *) { return std::make_unique<Link>(&board); });
        backend.refresh();
        QVERIFY(backend.hasScreen());
        backend.showPage("gif");
        QVERIFY(backend.sending());
        QVERIFY(!backend.assignText(0, 0, "KC_B")); // the upload has the keyboard
        QTRY_VERIFY(!backend.sending());
        QCOMPARE(board.screenReports.size(), 2);
        QCOMPARE(backend.progress(), 1.0);
    }

    void uploadsAPicture() {
        const QString path = dir.filePath("red.png");
        QImage image(10, 10, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(path));
        auto backend = connected();
        QVERIFY(!backend->hasScreen()); // only the AL80 has this protocol

        QVector<QByteArray> frames;
        int fps = 0;
        QString error;
        QVERIFY(screen::loadFrames(path, 64, 42, true, &frames, &fps, &error));
        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames[0].size(), 96 * 64 * 2);
        QCOMPARE(frames[0].left(2), QByteArray::fromHex("f800"));
    }

    void followsTheOmarchyTheme() {
        QTemporaryDir current;
        QDir(current.path()).mkpath("theme");
        QFile colors(current.filePath("theme/colors.toml"));
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("mode = \"light\"\nbackground = \"#ffffff\"\nforeground = \"#000000\"\naccent = \"#112233\"\n");
        colors.close();
        Theme theme(current.path());
        QVERIFY(theme.light());
        QCOMPARE(theme.background(), QColor("#ffffff"));
        QCOMPARE(theme.accent(), QString("#112233"));
        QVERIFY(theme.surface().lightnessF() < 1 && theme.surface().lightnessF() > 0.85);
    }

    void layerNamesAreReadyWhenTheViewUpdates() {
        board.keys[0] = 0x04;
        auto backend = connected();
        QStringList seen;
        connect(backend.get(), &Backend::keysChanged, this,
                [&] { seen = QStringList{backend->layerNames().value(1)}; }, Qt::DirectConnection);
        QVERIFY(backend->assignText(0, 0, "MO(1)"));
        QCOMPARE(seen, QStringList{"Fn"});
        QCOMPARE(backend->keys()[0].toMap()["label"].toString(), QString("Fn"));
    }

    void fallsBackToKeyEvents() {
        board.hasMatrix = false;
        board.keys[0] = 0x04; // KC_A
        auto backend = connected();
        backend->setTesting(true);
        QVERIFY(!backend->matrixTest());
        backend->keyEvent(30 + 8, "A", true);
        QVERIFY(backend->pressed()[0].toBool());
        backend->keyEvent(30 + 8, "A", false);
        QVERIFY(!backend->pressed()[0].toBool());
    }
};

QTEST_GUILESS_MAIN(ViakeyTests)
#include "viakey_tests.moc"
