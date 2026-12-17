#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QtGlobal>

// 聊天室通信协议：一行一个 JSON 对象（UTF-8，'\n' 结尾）。
// 客户端 -> 服务器：login / message / private / logout
// 服务器 -> 客户端：login_ok / login_error / userlist / user_joined / user_left /
//                   message / private / system / error / shutdown
namespace ChatProtocol {

inline constexpr quint16 kDefaultPort = 8888;
inline constexpr int kMaxLineBytes = 64 * 1024;   // 单行最大字节数，防止恶意客户端撑爆内存
inline constexpr int kMaxNicknameLength = 20;
inline constexpr int kMaxMessageLength = 2000;

// 把 JSON 对象编码成“紧凑 JSON + 换行”的一帧，可直接写入 QTcpSocket
QByteArray encode(const QJsonObject &object);

// 解析一行 UTF-8 文本。失败时返回 false 并给出中文原因
bool parseLine(const QByteArray &line, QJsonObject *object, QString *error);

// 时间字符串 HH:mm:ss
QString timeText();

// 校验昵称。通过返回空字符串，否则返回中文原因
QString validateNickname(const QString &nickname);
// 校验消息正文。通过返回空字符串，否则返回中文原因
QString validateMessage(const QString &text);
// 从 online 用户列表中安全取出字符串数组
QStringList usersFromJson(const QJsonObject &object);

// ---- 客户端 -> 服务器 ----
QJsonObject makeLogin(const QString &nickname);
QJsonObject makeMessage(const QString &text);
QJsonObject makePrivate(const QString &to, const QString &text);
QJsonObject makeLogout();

// ---- 服务器 -> 客户端 ----
QJsonObject makeLoginOk(const QString &nickname, const QStringList &users);
QJsonObject makeLoginError(const QString &reason);
QJsonObject makeUserList(const QStringList &users);
QJsonObject makeUserJoined(const QString &nickname);
QJsonObject makeUserLeft(const QString &nickname);
QJsonObject makeBroadcast(const QString &sender, const QString &text, const QString &time);
QJsonObject makePrivateMessage(const QString &sender, const QString &to,
                               const QString &text, const QString &time);
QJsonObject makeSystem(const QString &text, const QString &time);
QJsonObject makeError(const QString &text);
QJsonObject makeShutdown(const QString &text);

} // namespace ChatProtocol
