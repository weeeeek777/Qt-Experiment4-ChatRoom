#include "chatprotocol.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

namespace ChatProtocol {

QByteArray encode(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

bool parseLine(const QByteArray &line, QJsonObject *object, QString *error)
{
    if (line.size() > kMaxLineBytes) {
        if (error) *error = QStringLiteral("消息超过了单行上限（64KB）");
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error) *error = QStringLiteral("JSON 解析失败：%1").arg(parseError.errorString());
        return false;
    }
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("消息必须是一个 JSON 对象");
        return false;
    }
    const QJsonObject obj = doc.object();
    if (!obj.value(QStringLiteral("type")).isString()
        || obj.value(QStringLiteral("type")).toString().isEmpty()) {
        if (error) *error = QStringLiteral("消息缺少 type 字段");
        return false;
    }
    if (object) *object = obj;
    return true;
}

QString timeText()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
}

QString validateNickname(const QString &nickname)
{
    const QString name = nickname.trimmed();
    if (name.isEmpty())
        return QStringLiteral("昵称不能为空");
    if (name.size() > kMaxNicknameLength)
        return QStringLiteral("昵称不能超过 %1 个字符").arg(kMaxNicknameLength);
    static const QRegularExpression bad(QStringLiteral("[\\s\\x00-\\x1f\\x7f]"));
    if (name.contains(bad))
        return QStringLiteral("昵称不能包含空格或控制字符");
    if (name.contains(QLatin1Char('"')))
        return QStringLiteral("昵称不能包含双引号");
    return QString();
}

QString validateMessage(const QString &text)
{
    const QString body = text.trimmed();
    if (body.isEmpty())
        return QStringLiteral("消息内容不能为空");
    if (body.size() > kMaxMessageLength)
        return QStringLiteral("消息不能超过 %1 个字符").arg(kMaxMessageLength);
    return QString();
}

QStringList usersFromJson(const QJsonObject &object)
{
    QStringList users;
    const QJsonArray array = object.value(QStringLiteral("users")).toArray();
    users.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QString name = value.toString();
        if (!name.isEmpty())
            users.append(name);
    }
    return users;
}

QJsonObject makeLogin(const QString &nickname)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("login")},
                       {QStringLiteral("username"), nickname}};
}

QJsonObject makeMessage(const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                       {QStringLiteral("text"), text}};
}

QJsonObject makePrivate(const QString &to, const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("private")},
                       {QStringLiteral("to"), to},
                       {QStringLiteral("text"), text}};
}

QJsonObject makeLogout()
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("logout")}};
}

QJsonObject makeLoginOk(const QString &nickname, const QStringList &users)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("login_ok")},
                       {QStringLiteral("username"), nickname},
                       {QStringLiteral("users"), QJsonArray::fromStringList(users)}};
}

QJsonObject makeLoginError(const QString &reason)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("login_error")},
                       {QStringLiteral("reason"), reason}};
}

QJsonObject makeUserList(const QStringList &users)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("userlist")},
                       {QStringLiteral("users"), QJsonArray::fromStringList(users)}};
}

QJsonObject makeUserJoined(const QString &nickname)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("user_joined")},
                       {QStringLiteral("username"), nickname}};
}

QJsonObject makeUserLeft(const QString &nickname)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("user_left")},
                       {QStringLiteral("username"), nickname}};
}

QJsonObject makeBroadcast(const QString &sender, const QString &text, const QString &time)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                       {QStringLiteral("sender"), sender},
                       {QStringLiteral("text"), text},
                       {QStringLiteral("time"), time}};
}

QJsonObject makePrivateMessage(const QString &sender, const QString &to,
                               const QString &text, const QString &time)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("private")},
                       {QStringLiteral("sender"), sender},
                       {QStringLiteral("to"), to},
                       {QStringLiteral("text"), text},
                       {QStringLiteral("time"), time}};
}

QJsonObject makeSystem(const QString &text, const QString &time)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("system")},
                       {QStringLiteral("text"), text},
                       {QStringLiteral("time"), time}};
}

QJsonObject makeError(const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("error")},
                       {QStringLiteral("text"), text}};
}

QJsonObject makeShutdown(const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("shutdown")},
                       {QStringLiteral("text"), text}};
}

} // namespace ChatProtocol
