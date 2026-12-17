#include <QCoreApplication>
#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <sqlite3.h>
#include <iostream>
#include <stdexcept>

namespace {

// Execute one statement on the caller-owned, in-memory fixture connection.
// A failure is returned as an exception before the connection is removed.
void execute(QSqlDatabase &database, const QString &sql) {
    QSqlQuery query(database);
    if (!query.exec(sql)) throw std::runtime_error(query.lastError().text().toStdString());
}

// Return the first column of a single fixture query; the query is finalized
// before this function returns and never owns the underlying connection.
QString scalar(QSqlDatabase &database, const QString &sql) {
    QSqlQuery query(database);
    if (!query.exec(sql) || !query.next()) throw std::runtime_error(query.lastError().text().toStdString());
    return query.value(0).toString();
}

// A failed condition is reported by the test process, not by a product UI.
void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

} // namespace

// Exercise the explicitly selected QSQLITE plugin against a private in-memory
// database. The selected provider is linked directly for source-ID comparison;
// static bundle inspection remains necessary to establish image bindings.
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QString connection = QStringLiteral("society-sqlite-driver-fixture");
    try {
        require(argc == 2, "an explicit Qt plugin directory is required");
        const auto plugins = QDir(QString::fromLocal8Bit(argv[1])).absolutePath();
        require(QDir(plugins).exists(), "the Qt plugin directory is missing");
        QCoreApplication::setLibraryPaths({plugins});
        {
            auto database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            database.setDatabaseName(QStringLiteral(":memory:"));
            if (!database.open()) throw std::runtime_error(database.lastError().text().toStdString());
            require(scalar(database, QStringLiteral("SELECT sqlite_source_id()")) == QString::fromLatin1(sqlite3_sourceid()),
                    "the driver and selected SQLite provider have different source IDs");
            execute(database, QStringLiteral("CREATE VIRTUAL TABLE f3 USING fts3(content)"));
            execute(database, QStringLiteral("INSERT INTO f3 VALUES('alpha beta')"));
            require(scalar(database, QStringLiteral("SELECT count(*) FROM f3 WHERE f3 MATCH '(alpha OR gamma) AND beta'")) == "1",
                    "the driver lacks FTS3 parenthesized queries");
            execute(database, QStringLiteral("CREATE VIRTUAL TABLE f4 USING fts4(content)"));
            execute(database, QStringLiteral("CREATE VIRTUAL TABLE f5 USING fts5(content)"));
            execute(database, QStringLiteral("CREATE VIRTUAL TABLE boxes USING rtree(id,x1,x2,y1,y2)"));
            execute(database, QStringLiteral("CREATE VIRTUAL TABLE shapes USING geopoly"));
            require(scalar(database, QStringLiteral("SELECT printf('%.1f',sqrt(9.0))")) == "3.0",
                    "the driver lacks SQLite math functions");
            require(scalar(database, QStringLiteral("SELECT json_extract('{\"ok\":1}', '$.ok')")) == "1",
                    "the driver lacks SQLite JSON functions");
            database.close();
        }
        QSqlDatabase::removeDatabase(connection);
        return 0;
    } catch (const std::exception &error) {
        QSqlDatabase::removeDatabase(connection);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
