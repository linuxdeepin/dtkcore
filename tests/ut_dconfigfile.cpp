// SPDX-FileCopyrightText: 2021 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <DConfigFile>
#include <DStandardPaths>
#include <QBuffer>
#include <QDir>
#include <QFileInfo>

#include <gtest/gtest.h>
#include "test_helper.hpp"

#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
#define type typeId  // In qt6 type is deprecated and typeId should be used, this macro is for more convenient compatibility with qt6
#endif

DCORE_USE_NAMESPACE

static constexpr char const *LocalPrefix = "/tmp/example";
static QString NoAppId;

class ut_DConfigFile : public testing::Test
{
protected:
    static void SetUpTestCase() {
        home.set("HOME", "/tmp/home");
        dsgDataDir.set("DSG_DATA_DIRS", PREFIX"/share/dsg");
    }
    static void TearDownTestCase() {
        dsgDataDir.restore();
        home.restore();
    }
    virtual void TearDown() override;

    const char *APP_ID = "org.foo.appid";
    const char *FILE_NAME = "org.foo.name";
    QString metaPath = QString("%1" PREFIX"/share/dsg/configs/%2").arg(LocalPrefix, APP_ID);
    QString metaGlobalPath = QString("%1" PREFIX"/share/dsg/configs").arg(LocalPrefix);
    QString overridePath = QString("%1" PREFIX"/share/dsg/configs/overrides/%2/%3").arg(LocalPrefix, APP_ID, FILE_NAME);
    const char *OTHER_APP_ID = "tests_other";
    QString noAppidMetaPath = QString("%1" PREFIX"/share/dsg/configs").arg(LocalPrefix);
    QString noAppidOverridePath = QString("%1" PREFIX"/share/dsg/configs/overrides/%2").arg(LocalPrefix, FILE_NAME);
    uint uid = getuid();
    static EnvGuard dsgDataDir;
    static EnvGuard home;
};
EnvGuard ut_DConfigFile::dsgDataDir;
EnvGuard ut_DConfigFile::home;


void ut_DConfigFile::TearDown() {
    QDir(LocalPrefix).removeRecursively();
}

TEST_F(ut_DConfigFile, testLoad) {
    QByteArray meta = R"delimiter(
{
    "magic": "dsg.config.meta",
    "version": "1.0",
    "contents": {
        "canExit": {
            "value": false,
            "serial": 0,
            "name": "I am name",
            "name[zh_CN]": "我是名字",
            "description": "我是描述",
            "description[en_US]": "I am description",
            "permissions": "readwrite",
            "visibility": "private"
        }
    }
}
        )delimiter";

    QBuffer buffer;
    buffer.setData(meta);

    DConfigFile config(APP_ID, FILE_NAME);
    ASSERT_TRUE(config.load(&buffer, {}));
    ASSERT_EQ(config.meta()->keyList(), QStringList{QLatin1String("canExit")});

    QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
    ASSERT_EQ(config.value("canExit", userCache.get()).toBool(), false);

    ASSERT_EQ(config.meta()->version().major, 1);
    ASSERT_EQ(config.meta()->version().minor, 0);

    ASSERT_EQ(config.meta()->visibility("canExit"), DConfigFile::Private);

    ASSERT_EQ(config.meta()->displayName("canExit", QLocale::AnyLanguage), "I am name");
    ASSERT_EQ(config.meta()->displayName("canExit", QLocale::Chinese), QString("我是名字"));

    ASSERT_EQ(config.meta()->description("canExit", QLocale::AnyLanguage), "我是描述");
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    // Qt 6.12 resolves QLocale::AnyLanguage to en_US, so QLocale::English
    // compares equal to QLocale::AnyLanguage and takes the fallback branch.
    ASSERT_EQ(config.meta()->description("canExit", QLocale::English), "我是描述");
#else
    ASSERT_EQ(config.meta()->description("canExit", QLocale::English), "I am description");
#endif

    ASSERT_EQ(config.meta()->permissions("canExit"), DConfigFile::ReadWrite);
}

TEST_F(ut_DConfigFile, setValueTypeCheck) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    DConfigFile config(APP_ID, FILE_NAME);
    config.load(LocalPrefix);
    QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
    userCache->load(LocalPrefix);
    {
        const auto type = config.value("canExit", userCache.get()).type();
        ASSERT_TRUE(config.setValue("canExit", false, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("canExit", "true", "test", userCache.get()));
        ASSERT_FALSE(config.setValue("canExit", "true2", "test", userCache.get()));
        ASSERT_EQ(config.value("canExit", userCache.get()).type(), type);
    }
    {
        const auto type = config.value("key2", userCache.get()).type();
        ASSERT_TRUE(config.setValue("key2", "121", "test", userCache.get()));
        ASSERT_FALSE(config.setValue("key2", 121, "test", userCache.get()));
        ASSERT_EQ(config.value("key2", userCache.get()).type(), type);
    }
    {
        const auto type = config.value("number", userCache.get()).type();
        ASSERT_TRUE(config.setValue("number", 1, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("number", 2.0, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("number", "3", "test", userCache.get()));
        ASSERT_FALSE(config.setValue("number", "1ab", "test", userCache.get()));
        ASSERT_EQ(config.value("number", userCache.get()).type(), type);
    }
    {
       const auto type = config.value("numberDouble", userCache.get()).type();
       ASSERT_TRUE(config.setValue("numberDouble", 1.2, "test", userCache.get()));
       ASSERT_EQ(config.value("numberDouble", userCache.get()), 1.2);
   }
    // The default literal in meta is "1.0" (a float literal); toVariant()
    // would normally degrade it to qlonglong, losing the float intent. With
    // the raw-text float detection fix, the default must stay double so that
    // a later `dde-dconfig set -v 1.3` takes the Double branch.
    {
        const auto defaultValue = config.value("numberDouble", userCache.get());
        ASSERT_EQ(defaultValue.userType(), static_cast<int>(QMetaType::Double));
    }
    // Conversely, "number" has default literal "1" (no fractional part), so
    // it must remain an integer.
    {
        const auto defaultValue = config.value("number", userCache.get());
        ASSERT_EQ(defaultValue.userType(), static_cast<int>(QMetaType::LongLong));
    }
    {
        const auto type = config.value("array", userCache.get()).type();
        const QStringList array{"value1", "value2"};
        ASSERT_TRUE(config.setValue("array", QStringList(), "test", userCache.get()));
        ASSERT_TRUE(config.setValue("array", array, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("array", QJsonDocument::fromJson("[]").toVariant(), "test", userCache.get()));
        ASSERT_FALSE(config.setValue("array", "", "test", userCache.get()));
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        ASSERT_FALSE(config.setValue("array", "value1", "test", userCache.get()));
#else
        ASSERT_TRUE(config.setValue("array", "value1", "test", userCache.get()));
#endif
        ASSERT_EQ(config.value("array", userCache.get()).type(), type);
    }
    {
        const auto type = config.value("array_map", userCache.get()).type();
        QVariantList array;
        QVariantMap map1;
        map1["key1"] = "value1";
        map1["key2"] = "value2";
        array.append(map1);
        ASSERT_EQ(config.value("array_map", userCache.get()).toList(), array);
        ASSERT_TRUE(config.setValue("array_map", QVariantList(), "test", userCache.get()));
        ASSERT_TRUE(config.setValue("array_map", array, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("array_map", QJsonDocument::fromJson("[]").toVariant(), "test", userCache.get()));
        ASSERT_FALSE(config.setValue("array_map", "", "test", userCache.get()));
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        ASSERT_FALSE(config.setValue("array_map", "value1", "test", userCache.get()));
#else
        ASSERT_TRUE(config.setValue("array_map", "value1", "test", userCache.get()));
#endif
        ASSERT_EQ(config.value("array_map", userCache.get()).type(), type);
    }
    {
        const auto type = config.value("map", userCache.get()).type();
        QVariantMap map;
        map.insert("key1", "value1");
        map.insert("key2", "value2");
        ASSERT_TRUE(config.setValue("map", QVariantMap(), "test", userCache.get()));
        ASSERT_TRUE(config.setValue("map", map, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("map", QJsonDocument::fromJson("{}").toVariant(), "test", userCache.get()));
        ASSERT_FALSE(config.setValue("map", QJsonDocument::fromJson("[]").toVariant(), "test", userCache.get()));
        ASSERT_FALSE(config.setValue("map", "key1", "test", userCache.get()));
        ASSERT_EQ(config.value("map", userCache.get()).type(), type);
    }
    {
        const auto type = config.value("map_array", userCache.get()).type();
        QVariantMap map;
        map.insert("key1", QStringList{"value1"});
        map.insert("key2", QStringList{"value2"});
        #if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        ASSERT_EQ(config.value("map_array", userCache.get()).toMap(), map);
        #else
        auto ret = config.value("map_array", userCache.get()).toMap();
        ASSERT_EQ(ret.keys(), map.keys());
        auto value1 = ret.values();
        auto value2 = map.values();
        ASSERT_EQ(value1.size(), value2.size());
        for(std::size_t i = 0; i < value1.size(); ++i){
            ASSERT_EQ(value1[i].toStringList(), value2[i].toStringList());
        }
        #endif
        ASSERT_TRUE(config.setValue("map_array", QVariantMap(), "test", userCache.get()));
        ASSERT_TRUE(config.setValue("map_array", map, "test", userCache.get()));
        ASSERT_TRUE(config.setValue("map_array", QJsonDocument::fromJson("{}").toVariant(), "test", userCache.get()));
        ASSERT_FALSE(config.setValue("map_array", "", "test", userCache.get()));
        ASSERT_FALSE(config.setValue("map_array", "value1", "test", userCache.get()));
        ASSERT_EQ(config.value("map_array", userCache.get()).type(), type);
    }
}

TEST_F(ut_DConfigFile, fileIODevice) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);

        config.setValue("canExit", false, "test", userCache.get());
        config.setValue("key2", QString("128"), "test", userCache.get());

        ASSERT_TRUE(config.save(LocalPrefix));
        ASSERT_TRUE(userCache->save(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));
        ASSERT_EQ(config.value("canExit", userCache.get()), false);
        ASSERT_EQ(config.value("key2", userCache.get()).toString(), QString("128"));
    }
}

TEST_F(ut_DConfigFile, appmeta) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);

        config.load(LocalPrefix);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));
        ASSERT_EQ(config.value("key3", userCache.get()).toString(), QString("application"));
    }
}

TEST_F(ut_DConfigFile, globalmeta) {

    FileCopyGuard guard(":/data/dconf-global.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    DConfigFile config(APP_ID, FILE_NAME);
    ASSERT_TRUE(config.load(LocalPrefix));
    QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
    ASSERT_TRUE(userCache->load(LocalPrefix));
    ASSERT_EQ(config.value("key3", userCache.get()), QString("global"));
}

TEST_F(ut_DConfigFile, meta) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    FileCopyGuard guard2(":/data/dconf-global.meta.json", QString("%1/%2.json").arg(metaGlobalPath, FILE_NAME));
    DConfigFile config(APP_ID, FILE_NAME);
    ASSERT_TRUE(config.load(LocalPrefix));
    QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
    ASSERT_TRUE(userCache->load(LocalPrefix));
    ASSERT_EQ(config.value("key3", userCache.get()), QString("application"));
    const QStringList array{"value1", "value2"};
    ASSERT_EQ(config.value("array", userCache.get()).toStringList(), array);
    QVariantMap map;
    map.insert("key1", "value1");
    map.insert("key2", "value2");
    ASSERT_EQ(config.value("map", userCache.get()).toMap(), map);
}

TEST_F(ut_DConfigFile, fileOverride) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));
        ASSERT_EQ(config.value("key3", userCache.get()), QString("application"));
    }

    FileCopyGuard guard1(":/data/dconf-example.override.json", QString("%1/%2.json").arg(overridePath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));
        ASSERT_EQ(config.value("key3", userCache.get()), QString("override"));
    }

    FileCopyGuard guard2(":/data/dconf-override/dconf-example.override.a.json", QString("%1/a/%2.json").arg(overridePath, FILE_NAME));
    {
        {
            DConfigFile config(APP_ID, FILE_NAME, "/a");
            config.load(LocalPrefix);
            QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
            ASSERT_TRUE(userCache->load(LocalPrefix));
            ASSERT_EQ(config.value("key3", userCache.get()).toString(), QString("override /a"));
        }
    }

    FileCopyGuard guard3(":/data/dconf-override/dconf-example.override.a.b.json", QString("%1/a/b/%2.json").arg(overridePath, FILE_NAME));
    {
        {
            DConfigFile config(APP_ID, FILE_NAME, "/a/b");
            config.load(LocalPrefix);
            QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
            ASSERT_TRUE(userCache->load(LocalPrefix));
            ASSERT_EQ(config.value("key3", userCache.get()).toString(), QString("override /a/b"));
        }
    }
}

TEST_F(ut_DConfigFile, metaPathSearchesAllDataDirsAtEachSubpathLevel) {
    const QStringList dataRoots{"/usr/share/dsg", "/var/lib/linglong/entries/share/dsg"};
    EnvGuard dataDirs;
    dataDirs.set("DSG_DATA_DIRS", QFile::encodeName(dataRoots.join(QDir::listSeparator())), false);

    QStringList candidates;
    for (const QString &scope : {QString("/") + APP_ID, QString()}) {
        for (const QString &level : {QString("/a/b/c"), QString("/a/b"), QString("/a"), QString()}) {
            for (const QString &root : dataRoots) {
                candidates.append(QString("%1%2/configs%3%4/%5.json").arg(LocalPrefix, root, scope, level, FILE_NAME));
            }
        }
    }

    const QString systemAppRoot = candidates.at(6);
    const QString linglongAppParent = candidates.at(3);
    {
        FileCopyGuard systemMeta(":/data/dconf-example.meta.json", systemAppRoot);
        FileCopyGuard linglongMeta(":/data/dconf-example.meta.json", linglongAppParent);
        DConfigFile config(APP_ID, FILE_NAME, "/a//b/./c/missing/..");
        EXPECT_EQ(config.meta()->metaPath(LocalPrefix), linglongAppParent);
    }

    for (const QString &candidate : candidates) {
        ASSERT_TRUE(QDir().mkpath(QFileInfo(candidate).path()));
        ASSERT_TRUE(QFile::copy(":/data/dconf-example.meta.json", candidate));
    }

    DConfigFile missingLeaf(APP_ID, FILE_NAME, "/a/b/c/missing");
    EXPECT_EQ(missingLeaf.meta()->metaPath(LocalPrefix), candidates.first());

    DConfigFile config(APP_ID, FILE_NAME, "/a/b/c");
    for (const QString &candidate : candidates) {
        bool useAppId = false;
        EXPECT_EQ(config.meta()->metaPath(LocalPrefix, &useAppId), candidate);
        EXPECT_EQ(useAppId, candidate.contains(QString("/configs/") + APP_ID + '/'));
        ASSERT_TRUE(QFile::remove(candidate));
    }
    EXPECT_TRUE(config.meta()->metaPath(LocalPrefix).isEmpty());

    const QString systemLeaf = candidates.first();
    const QString linglongLeaf = candidates.at(1);
    ASSERT_TRUE(QDir().mkpath(systemLeaf));
    FileCopyGuard linglongMeta(":/data/dconf-example.meta.json", linglongLeaf);
    EXPECT_EQ(config.meta()->metaPath(LocalPrefix), linglongLeaf);
}

TEST_F(ut_DConfigFile, subpathsIncludesNestedOverrides) {
    const QString source = ":/data/dconf-example.override.json";
    FileCopyGuard meta(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(noAppidMetaPath, FILE_NAME));
    FileCopyGuard root(source, overridePath + "/root.json");
    FileCopyGuard parent(source, overridePath + "/a/parent.json");
    FileCopyGuard leaf(source, overridePath + "/a/b/c/leaf.json");
    FileCopyGuard duplicate(source, noAppidOverridePath + "/a/common.json");
    FileCopyGuard generic(source, noAppidOverridePath + "/generic/child/value.json");
    FileCopyGuard other(source, overridePath + "/other/value.txt");

    DConfigFile config(APP_ID, FILE_NAME);
    const QStringList expected{"/a", "/a/b/c", "/generic/child"};
    EXPECT_EQ(config.meta()->subpaths(LocalPrefix), expected);

    DConfigFile branch(APP_ID, FILE_NAME, "/a");
    EXPECT_EQ(branch.meta()->subpaths(LocalPrefix), QStringList{"/b/c"});
    DConfigFile genericConfig(APP_ID, FILE_NAME, "/generic");
    EXPECT_EQ(genericConfig.meta()->subpaths(LocalPrefix), QStringList{"/child"});
    DConfigFile leafConfig(APP_ID, FILE_NAME, "/a/b/c");
    EXPECT_TRUE(leafConfig.meta()->subpaths(LocalPrefix).isEmpty());
    DConfigFile missing(APP_ID, FILE_NAME, "/missing");
    EXPECT_TRUE(missing.meta()->subpaths(LocalPrefix).isEmpty());
}

TEST_F(ut_DConfigFile, subpathsIgnoresOtherResourcesInAppOverrideDirectory) {
    const QString resourceOverridePath = QFileInfo(overridePath).path() + QLatin1Char('/') + QLatin1String(APP_ID);
    const QString source = ":/data/dconf-example.override.json";
    FileCopyGuard meta(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, APP_ID));
    FileCopyGuard root(source, resourceOverridePath + "/root.json");
    FileCopyGuard leaf(source, resourceOverridePath + "/a/b/leaf.json");
    FileCopyGuard sibling(source, overridePath + "/child/sibling.json");

    DConfigFile config(APP_ID, APP_ID);
    ASSERT_TRUE(config.load(LocalPrefix));
    EXPECT_EQ(config.meta()->subpaths(LocalPrefix), QStringList{"/a/b"});
}

TEST_F(ut_DConfigFile, cacheSubpathsIncludesOnlyMatchingNestedFiles) {
    DConfigFile config(APP_ID, FILE_NAME);
    QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
    const QString source = ":/data/dconf-example.override.json";
    const QString filename = QString(FILE_NAME) + ".json";
    for (auto cache : {config.globalCache(), userCache.data()}) {
        const QString prefix = cache->isGlobal() ? "/global" : "/user";
        cache->setCachePathPrefix(prefix);
        const QString root = QString(LocalPrefix) + prefix + "/" + APP_ID;
        FileCopyGuard rootFile(source, root + "/" + filename);
        FileCopyGuard parent(source, root + "/a/" + filename);
        FileCopyGuard nested(source, root + "/a/b/c/" + filename);
        FileCopyGuard other(source, root + "/other/different.json");

        const QStringList expected{"/a", "/a/b/c"};
        EXPECT_EQ(cache->subpaths(LocalPrefix), expected);

        DConfigFile branch(APP_ID, FILE_NAME, "/a");
        QScopedPointer<DConfigCache> branchUser(branch.createUserCache(uid));
        auto branchCache = cache->isGlobal() ? branch.globalCache() : branchUser.data();
        branchCache->setCachePathPrefix(prefix);
        EXPECT_EQ(branchCache->subpaths(LocalPrefix), QStringList{"/b/c"});
    }
}

TEST_F(ut_DConfigFile, fileOverrideMissingSubpath) {
    FileCopyGuard meta(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    FileCopyGuard rootOverride(":/data/dconf-example.override.json", QString("%1/%2.json").arg(overridePath, FILE_NAME));

    {
        DConfigFile config(APP_ID, FILE_NAME, "/missing/username");
        ASSERT_TRUE(config.load(LocalPrefix));
        EXPECT_EQ(config.meta()->value("key3").toString(), QString("override"));
    }

    FileCopyGuard parentOverride(":/data/dconf-override/dconf-example.override.a.json", QString("%1/a/%2.json").arg(overridePath, FILE_NAME));
    ASSERT_FALSE(QDir(overridePath + "/a/b").exists());
    for (const QString &subpath : {QString("/a/b"), QString("/a/b/username")}) {
        SCOPED_TRACE(subpath.toStdString());
        DConfigFile config(APP_ID, FILE_NAME, subpath);
        ASSERT_TRUE(config.load(LocalPrefix));
        EXPECT_EQ(config.meta()->value("key3").toString(), QString("override /a"));
    }

    // An existing leaf without override files must also inherit its parent.
    ASSERT_TRUE(QDir().mkpath(overridePath + "/a/b"));
    {
        DConfigFile config(APP_ID, FILE_NAME, "/a/b");
        ASSERT_TRUE(config.load(LocalPrefix));
        EXPECT_EQ(config.meta()->value("key3").toString(), QString("override /a"));
    }

    FileCopyGuard leafOverride(":/data/dconf-override/dconf-example.override.a.b.json", QString("%1/a/b/%2.json").arg(overridePath, FILE_NAME));
    DConfigFile config(APP_ID, FILE_NAME, "/a/b/username");
    ASSERT_TRUE(config.load(LocalPrefix));
    EXPECT_EQ(config.meta()->value("key3").toString(), QString("override /a/b"));
}

TEST_F(ut_DConfigFile, fileOverrideNoExistItem) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    FileCopyGuard guard2(":/data/dconf-example.override.noexistitem.json", QString("%1/%2.json").arg(overridePath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        ASSERT_FALSE(config.meta()->keyList().contains("noexistitem"));
    }
}

TEST_F(ut_DConfigFile, noAppIdWithGlobalConfiguration) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(noAppidMetaPath, FILE_NAME));
    {
        DConfigFile config(NoAppId, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        ASSERT_EQ(config.value("key3"), QString("application"));
        config.setValue("key3", "global-with-no-appid", "test");
        config.save(LocalPrefix);
    }
    {
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        ASSERT_EQ(config.value("key3"), "global-with-no-appid");
    }
}

TEST_F(ut_DConfigFile, noAppIdWithUserConfiguration) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(noAppidMetaPath, FILE_NAME));
    {
        DConfigFile config(NoAppId, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));
        ASSERT_EQ(config.value("key2", userCache.get()), QString("125"));
        config.setValue("key2", "user-with-no-appid", "test", userCache.get());
        ASSERT_TRUE(userCache->save(LocalPrefix));
    }
    {
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        ASSERT_EQ(config.value("key2", userCache.get()), "user-with-no-appid");
    }
}

TEST_F(ut_DConfigFile, noAppIdUserConfiguration) {

    // meta安装在公共目录，使用空的appid设置配置项， 则无论是否传入appid，获取的是均为空appid的cache值
    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(noAppidMetaPath, FILE_NAME));
    {
        // 不传入appid设置配置项
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        config.setValue("key2", "user-with-no-appid", "test", userCache.get());
        userCache->save(LocalPrefix);
    }
    {
        // 不传入appid，获取的为空appid的值
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        ASSERT_EQ(config.value("key2", userCache.get()), "user-with-no-appid");
    }
}

TEST_F(ut_DConfigFile, appIdOverrideNoAppIdUserConfiguration) {

    // meta安装在公共目录，appid覆盖了meta文件，使用空的appid设置配置项， 则无论是否传入appid，获取的是均为空appid的cache值
    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(noAppidMetaPath, FILE_NAME));
    FileCopyGuard guard2(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        config.setValue("key2", "user-with-no-appid", "test", userCache.get());
        userCache->save(LocalPrefix);
    }
    {
        // 不传入appid，获取的为空appid的值
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        ASSERT_EQ(config.value("key2", userCache.get()), "user-with-no-appid");
    }
    {
        // 传入appid设置配置项
        DConfigFile config(APP_ID, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        config.setValue("key2", "user-with-appid", "test", userCache.get());
        userCache->save(LocalPrefix);
    }
    {
        // 不传入appid，获取的是空appid的值
        DConfigFile config(NoAppId, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        ASSERT_EQ(config.value("key2", userCache.get()), "user-with-no-appid");
    }
    {
        // 传入appid，获取的是含appid的值
        DConfigFile config(APP_ID, FILE_NAME);
        config.load(LocalPrefix);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->load(LocalPrefix);
        ASSERT_EQ(config.value("key2", userCache.get()).toString().toStdString(), "user-with-appid");
    }
}

TEST_F(ut_DConfigFile, setCachePathPrefix) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        config.globalCache()->setCachePathPrefix("/configs-global");
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->setCachePathPrefix("/configs-user");
        ASSERT_TRUE(userCache->load(LocalPrefix));
        ASSERT_EQ(config.value("key2", userCache.get()), QString("125"));
        ASSERT_EQ(config.value("key3", userCache.get()), QString("application"));

        config.setValue("key2", QString("user-config"), "test", userCache.get());
        config.setValue("key3", "global-config", "test", userCache.get());
        config.save(LocalPrefix);
        userCache->save(LocalPrefix);
    }
    {
        DConfigFile config(APP_ID, FILE_NAME);
        config.globalCache()->setCachePathPrefix("/configs-global");
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        userCache->setCachePathPrefix("/configs-user");
        ASSERT_TRUE(userCache->load(LocalPrefix));

        ASSERT_EQ(config.value("key2", userCache.get()), QString("user-config"));
        ASSERT_EQ(config.value("key3", userCache.get()), QString("global-config"));
    }
}

TEST_F(ut_DConfigFile, setSubpath) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME, "a/b");
        ASSERT_FALSE(config.load(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME, "/a/b");
        ASSERT_TRUE(config.load(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME, "/a/b/..");
        ASSERT_TRUE(config.load(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME, "/../a/b");
        ASSERT_FALSE(config.load(LocalPrefix));
    }
    {
        DConfigFile config(APP_ID, FILE_NAME, "/a/b/../../..");
        ASSERT_FALSE(config.load(LocalPrefix));
    }
}

TEST_F(ut_DConfigFile, loadRejectsSiblingPrefixSubpath) {
    FileCopyGuard base(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    FileCopyGuard sibling(":/data/dconf-example.meta.json", QString("%1-sibling/%2.json").arg(metaPath, FILE_NAME));

    DConfigFile config(APP_ID, FILE_NAME, QString("/../%1-sibling").arg(APP_ID));
    EXPECT_FALSE(config.load(LocalPrefix));
    EXPECT_TRUE(config.meta()->keyList().isEmpty());
}

TEST_F(ut_DConfigFile, rejectsInvalidAppIds) {
    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaGlobalPath, FILE_NAME));
    for (const QString &appId : {QString("."), QString(".."), QString("../outside"),
                                QString("org.foo/app"), QString("org.foo app"), QString("org.foo.app\n")}) {
        DConfigFile config(appId, FILE_NAME);
        EXPECT_FALSE(config.load(LocalPrefix)) << appId.toStdString();
        EXPECT_TRUE(config.meta()->metaPath(LocalPrefix).isEmpty()) << appId.toStdString();
    }
}

TEST_F(ut_DConfigFile, metaPathRejectsInvalidFilename) {
    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaGlobalPath, FILE_NAME));
    for (const QString &name : {QString("./") + FILE_NAME, QString(FILE_NAME) + '\n'}) {
        DConfigFile config(APP_ID, name);
        bool useAppId = true;
        EXPECT_TRUE(config.meta()->metaPath(LocalPrefix, &useAppId).isEmpty());
        EXPECT_FALSE(useAppId);
    }
}

TEST_F(ut_DConfigFile, streamLoadAllowsInvalidAppIds) {
    for (const QString &appId : {QString("."), QString(".."), QString("../outside"),
                                QString("org.foo/app"), QString("org.foo app"), QString("org.foo.app\n")}) {
        QFile meta(":/data/dconf-example.meta.json");
        DConfigFile config(appId, FILE_NAME);
        ASSERT_TRUE(config.load(&meta, {})) << appId.toStdString();
        EXPECT_TRUE(config.meta()->keyList().contains("canExit"));
    }
}

TEST_F(ut_DConfigFile, streamLoadAllowsValidAppIds) {
    for (const QString &appId : {QString(APP_ID), NoAppId, QString(".app"),
                                QString("..app"), QString("..."), QString("app-1_2")}) {
        QFile meta(":/data/dconf-example.meta.json");
        DConfigFile config(appId, FILE_NAME);
        ASSERT_TRUE(config.load(&meta, {})) << appId.toStdString();
        EXPECT_TRUE(config.meta()->keyList().contains("canExit"));
    }
}

TEST_F(ut_DConfigFile, cacheSaveRejectsEscapingSubpaths) {
    for (const QString &subpath : {QString("/../outside"), QString("/../org.foo.appid-sibling")}) {
        DConfigFile config(APP_ID, FILE_NAME, subpath);
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        for (DConfigCache *cache : {userCache.data(), config.globalCache()}) {
            cache->setCachePathPrefix("/cache");
            ASSERT_TRUE(cache->setValue("key", "value", 0, uid, APP_ID));
            EXPECT_FALSE(cache->save(LocalPrefix)) << subpath.toStdString();
        }
        EXPECT_FALSE(QFile::exists(QString("%1/cache%2/%3.json").arg(LocalPrefix, subpath.mid(3), FILE_NAME)));
    }
}

TEST_F(ut_DConfigFile, cacheLoadRejectsSiblingPrefixSubpath) {
    for (bool global : {false, true}) {
        const QString prefix = global ? "/cache-global" : "/cache-user";
        SCOPED_TRACE(prefix.toStdString());
        ASSERT_TRUE(QDir().mkpath(QString("%1%2/%3").arg(LocalPrefix, prefix, APP_ID)));

        DConfigFile siblingConfig(QString("%1-sibling").arg(APP_ID), FILE_NAME);
        QScopedPointer<DConfigCache> siblingUserCache(siblingConfig.createUserCache(uid));
        DConfigCache *siblingCache = global ? siblingConfig.globalCache() : siblingUserCache.data();
        siblingCache->setCachePathPrefix(prefix);
        ASSERT_TRUE(siblingCache->setValue("key", "sibling", 0, uid, APP_ID));
        ASSERT_TRUE(siblingCache->save(LocalPrefix));

        DConfigFile config(APP_ID, FILE_NAME, QString("/../%1-sibling").arg(APP_ID));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        DConfigCache *cache = global ? config.globalCache() : userCache.data();
        cache->setCachePathPrefix(prefix);
        ASSERT_TRUE(cache->load(LocalPrefix));
        EXPECT_TRUE(cache->keyList().isEmpty());
    }
}

TEST_F(ut_DConfigFile, cacheLoadRequiresExactSubpath) {
    const QString prefix = "/cache-user";
    DConfigFile rootConfig(APP_ID, FILE_NAME);
    QScopedPointer<DConfigCache> rootCache(rootConfig.createUserCache(uid));
    rootCache->setCachePathPrefix(prefix);
    ASSERT_TRUE(rootCache->setValue("key", "root", 0, uid, APP_ID));
    ASSERT_TRUE(rootCache->save(LocalPrefix));

    DConfigFile nestedConfig(APP_ID, FILE_NAME, "/a/b");
    QScopedPointer<DConfigCache> nestedCache(nestedConfig.createUserCache(uid));
    nestedCache->setCachePathPrefix(prefix);
    ASSERT_TRUE(nestedCache->load(LocalPrefix));
    EXPECT_TRUE(nestedCache->keyList().isEmpty());

    ASSERT_TRUE(nestedCache->setValue("key", "nested", 0, uid, APP_ID));
    ASSERT_TRUE(nestedCache->save(LocalPrefix));

    DConfigFile normalizedConfig(APP_ID, FILE_NAME, "/a//b/./");
    QScopedPointer<DConfigCache> normalizedCache(normalizedConfig.createUserCache(uid));
    normalizedCache->setCachePathPrefix(prefix);
    ASSERT_TRUE(normalizedCache->load(LocalPrefix));
    EXPECT_EQ(normalizedCache->value("key"), QString("nested"));
}

TEST_F(ut_DConfigFile, cacheSaveAllowsValidAppIds) {
    for (const QString &appId : {QString(APP_ID), NoAppId, QString(".app"),
                                QString("..app"), QString("..."), QString("app-1_2")}) {
        DConfigFile config(appId, FILE_NAME, "/nested");
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        for (DConfigCache *cache : {userCache.data(), config.globalCache()}) {
            const QString prefix = cache->isGlobal() ? "/cache-global" : "/cache-user";
            cache->setCachePathPrefix(prefix);
            ASSERT_TRUE(cache->setValue("key", "value", 0, uid, APP_ID));
            EXPECT_TRUE(cache->save(LocalPrefix));
            EXPECT_TRUE(QFile::exists(QString("%1%2/%3/nested/%4.json").arg(LocalPrefix, prefix, appId, FILE_NAME)));
        }
    }
}

TEST_F(ut_DConfigFile, userPublic) {

    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        ASSERT_TRUE(config.meta()->flags("publicConfig").testFlag(DConfigFile::UserPublic));
        ASSERT_FALSE(config.meta()->flags("canExit").testFlag(DConfigFile::UserPublic));
    }
}

TEST_F(ut_DConfigFile, setValueWithSerialComparison) {
    // 测试 DConfigCacheImpl::setValue 中的 serial 比较逻辑
    // 当值相同但 serial 不同时，应该返回 true（更新缓存）

    FileCopyGuard guard(":/data/dconf-serial-test.meta.json", QString("%1/%2.json").arg(metaPath, FILE_NAME));

    // 场景1: 值和 serial 都相同 → 返回 false
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));

        // 首次设置值，serial=0 从 meta 传入
        ASSERT_TRUE(config.setValue("testKey", "test_value", "test", userCache.get()));

        // 再次设置相同的值，serial 相同 → 返回 false
        ASSERT_FALSE(config.setValue("testKey", "test_value", "test", userCache.get()));
    }

    // 场景2: 值相同，serial 不同 → 返回 true（新修复的场景）
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));

        // 设置值，缓存中 serial=0
        ASSERT_TRUE(config.setValue("testKey", "test_value", "test", userCache.get()));

        // 使用 override 文件将 serial 升级到 1
        FileCopyGuard guard2(":/data/dconf-serial-test.override.json", QString("%1/%2.json").arg(overridePath, FILE_NAME));

        // 重新加载配置，此时 meta serial=1
        DConfigFile config2(APP_ID, FILE_NAME);
        ASSERT_TRUE(config2.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache2(config2.createUserCache(uid));
        ASSERT_TRUE(userCache2->load(LocalPrefix));

        // 设置相同的值，但 meta serial=1, cache serial=0 → 应该返回 true
        ASSERT_TRUE(config2.setValue("testKey", "test_value", "test", userCache2.get()));
    }

    // 场景3: 值不同，serial 相同 → 返回 true
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));

        // 设置初始值
        ASSERT_TRUE(config.setValue("testKey", "value1", "test", userCache.get()));

        // 设置不同的值，serial 相同 → 返回 true
        ASSERT_TRUE(config.setValue("testKey", "value2", "test", userCache.get()));
    }

    // 场景4: 值不同，serial 不同 → 返回 true
    {
        DConfigFile config(APP_ID, FILE_NAME);
        ASSERT_TRUE(config.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache(config.createUserCache(uid));
        ASSERT_TRUE(userCache->load(LocalPrefix));

        // 设置初始值
        ASSERT_TRUE(config.setValue("testKey", "value1", "test", userCache.get()));

        // 使用 override 文件将 serial 升级到 1
        FileCopyGuard guard2(":/data/dconf-serial-test.override.json", QString("%1/%2.json").arg(overridePath, FILE_NAME));

        // 重新加载配置
        DConfigFile config2(APP_ID, FILE_NAME);
        ASSERT_TRUE(config2.load(LocalPrefix));
        QScopedPointer<DConfigCache> userCache2(config2.createUserCache(uid));
        ASSERT_TRUE(userCache2->load(LocalPrefix));

        // 设置不同的值，serial 也不同 → 返回 true
        ASSERT_TRUE(config2.setValue("testKey", "value3", "test", userCache2.get()));
    }
}

class ut_DConfigFileCheckName : public ut_DConfigFile, public ::testing::WithParamInterface<std::tuple<QString, bool>>
{

};

TEST_P(ut_DConfigFileCheckName, checkName)
{
    const auto [fileName, isValid] = GetParam();
    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2.json").arg(metaPath, fileName));
    DConfigFile config(APP_ID, fileName);
    ASSERT_EQ(config.load(LocalPrefix), isValid);
}
INSTANTIATE_TEST_SUITE_P(checkName, ut_DConfigFileCheckName,
                         ::testing::Values(
                             std::tuple{QString("org-foo"), true},
                             std::tuple{QString("org foo"), true},
                             std::tuple{QString("org.foo2"), true},
                             std::tuple{QString("org/foo"), false},
                             std::tuple{QString("./org-foo"), false},
                             std::tuple{QString("../configs/org-foo"), false}));

class ut_DConfigFileCheckAppId : public ut_DConfigFile, public ::testing::WithParamInterface<std::tuple<QString, bool>>
{

};

TEST_P(ut_DConfigFileCheckAppId, checkAppId)
{
    const auto [appId, isValid] = GetParam();
    FileCopyGuard guard(":/data/dconf-example.meta.json", QString("%1/%2/%3.json").arg(noAppidMetaPath, appId, FILE_NAME));
    DConfigFile config(appId, FILE_NAME);
    ASSERT_EQ(config.load(LocalPrefix), isValid);
}
INSTANTIATE_TEST_SUITE_P(checkAppId, ut_DConfigFileCheckAppId,
                         ::testing::Values(
                             std::tuple{NoAppId, true},
                             std::tuple{QString("org-foo"), true},
                             std::tuple{QString("org foo"), false},
                             std::tuple{QString("org.foo2"), true},
                             std::tuple{QString("org/foo"), false},
                             std::tuple{QString("./org-foo"), false},
                             std::tuple{QString("../configs/org-foo"), false}));

TEST_F(ut_DConfigFile, failedSaveRetainsPendingChanges)
{
    FileCopyGuard meta(":/data/dconf-example.meta.json", metaPath + "/" + FILE_NAME + ".json");
    DConfigFile file(APP_ID, FILE_NAME);
    file.globalCache()->setCachePathPrefix("/global");
    ASSERT_TRUE(file.load(LocalPrefix));
    QScopedPointer<DConfigCache> user(file.createUserCache(uid));
    user->setCachePathPrefix("/user");
    ASSERT_TRUE(file.setValue("key2", "user-change", "test", user.data()));
    ASSERT_TRUE(file.setValue("key3", "global-change", "test"));

    for (auto cache : {user.data(), file.globalCache()}) {
        QFile blocker(QString(LocalPrefix) + (cache->isGlobal() ? "/global" : "/user"));
        ASSERT_TRUE(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        EXPECT_FALSE(cache->save(LocalPrefix));
        ASSERT_TRUE(blocker.remove());
        ASSERT_TRUE(cache->save(LocalPrefix, QJsonDocument::Compact, true));
    }

    DConfigFile loaded(APP_ID, FILE_NAME);
    loaded.globalCache()->setCachePathPrefix("/global");
    ASSERT_TRUE(loaded.load(LocalPrefix));
    QScopedPointer<DConfigCache> restored(loaded.createUserCache(uid));
    restored->setCachePathPrefix("/user");
    ASSERT_TRUE(restored->load(LocalPrefix));
    EXPECT_EQ(loaded.value("key2", restored.data()), QString("user-change"));
    EXPECT_EQ(loaded.value("key3"), QString("global-change"));
}

TEST_F(ut_DConfigFile, copyPreservesPendingGlobalWriteAndNumericType)
{
    FileCopyGuard meta(":/data/dconf-example.meta.json", metaPath + "/" + FILE_NAME + ".json");
    DConfigFile original(APP_ID, FILE_NAME);
    original.globalCache()->setCachePathPrefix("/global");
    ASSERT_TRUE(original.load(LocalPrefix));
    ASSERT_TRUE(original.setValue("numberDouble", 2.0, "test"));
    ASSERT_TRUE(original.setValue("number", 7, "test"));

    DConfigFile candidate(original);
    ASSERT_TRUE(candidate.meta()->load(LocalPrefix));
    ASSERT_TRUE(candidate.save(LocalPrefix));
    DConfigFile loaded(APP_ID, FILE_NAME);
    loaded.globalCache()->setCachePathPrefix("/global");
    ASSERT_TRUE(loaded.load(LocalPrefix));
    EXPECT_EQ(loaded.value("numberDouble").userType(), int(QMetaType::Double));
    EXPECT_EQ(loaded.value("numberDouble").toDouble(), 2.0);
    EXPECT_EQ(loaded.value("number").userType(), int(QMetaType::LongLong));
    EXPECT_EQ(loaded.value("number").toInt(), 7);
}

TEST_F(ut_DConfigFile, readOnlyDoesNotPopulateUserCache)
{
    FileCopyGuard meta(":/data/dconf-example.meta.json", metaPath + "/" + FILE_NAME + ".json");
    DConfigFile file(APP_ID, FILE_NAME);
    ASSERT_TRUE(file.load(LocalPrefix));
    QScopedPointer<DConfigCache> user(file.createUserCache(uid));
    EXPECT_FALSE(file.setValue("readonly", false, "test", user.data()));
    EXPECT_FALSE(user->value("readonly").isValid());
}

TEST_F(ut_DConfigFile, invalidOverrideDoesNotHideLaterValidOverride)
{
    QFile meta(":/data/dconf-example.meta.json");
    QBuffer invalid;
    invalid.setData(R"({"magic":"bad","version":"1.0","contents":{}})");
    QFile valid(":/data/dconf-example.override.json");
    DConfigFile file(APP_ID, FILE_NAME);
    ASSERT_TRUE(file.load(&meta, {&invalid, &valid}));
    EXPECT_EQ(file.value("key3"), QString("override"));
}
