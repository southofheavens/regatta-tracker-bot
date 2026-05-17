#include "DotEnv.h"

#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

#include <Poco/Data/Data.h>
#include <Poco/Data/PostgreSQL/Connector.h>
#include <Poco/Data/Session.h>

#include <Poco/Environment.h>

#include <Poco/String.h>

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/JSON/Parser.h>

#include <Poco/Exception.h>
#include <Poco/Net/HTTPSClientSession.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Net/HTTPResponse.h>
#include <Poco/Net/NetSSL.h>
#include <Poco/StreamCopier.h>

#include <Poco/Timespan.h>

namespace
{

std::string envReq(const std::string & key)
{
    if (not Poco::Environment::has(key)) {
        throw std::runtime_error(std::format("{} is not set", key));
    }
    return Poco::Environment::get(key);
}

std::string tgHttpsGet(std::string const & token, std::string const & pathAndQuery)
{
    Poco::Net::HTTPSClientSession session{"api.telegram.org"};
    session.setTimeout(Poco::Timespan(65, 0));

    std::string const path = "/bot" + token + pathAndQuery;
    Poco::Net::HTTPRequest req{Poco::Net::HTTPRequest::HTTP_GET, path};
    req.setVersion(Poco::Net::HTTPMessage::HTTP_1_1);
    req.setKeepAlive(false);
    req.setHost("api.telegram.org");
    session.sendRequest(req);

    Poco::Net::HTTPResponse response;
    std::istream & is = session.receiveResponse(response);

    std::string body;
    Poco::StreamCopier::copyToString(is, body);

    if (response.getStatus() != Poco::Net::HTTPResponse::HTTP_OK) {
        throw std::runtime_error(std::format("telegram GET {} HTTP {}: {}",
            pathAndQuery,
            static_cast<int>(response.getStatus()),
            body));
    }
    return body;
}

void ensureLongPolling(std::string const & token)
{
    // Иначе getUpdates молча пустой, если когда-то включали webhook
    const std::string resp = tgHttpsGet(token, "/deleteWebhook?drop_pending_updates=true");
    std::cerr << "telegram-bot: deleteWebhook " << resp << '\n' << std::flush;
}

void tgHttpsPost(std::string const & token, std::string const & methodPath, Poco::JSON::Object const & jsonBody)
{
    Poco::Net::HTTPSClientSession session{"api.telegram.org"};
    session.setTimeout(Poco::Timespan(30, 0));

    std::ostringstream bodyStream;
    jsonBody.stringify(bodyStream);
    std::string body = bodyStream.str();

    std::string const uri = "/bot" + token + methodPath;

    Poco::Net::HTTPRequest req(Poco::Net::HTTPRequest::HTTP_POST, uri);
    req.setVersion(Poco::Net::HTTPMessage::HTTP_1_1);
    req.setKeepAlive(false);
    req.setContentType("application/json");
    req.setContentLength(static_cast<std::streamsize>(body.size()));

    std::ostream & os = session.sendRequest(req);
    os << body;

    Poco::Net::HTTPResponse response;
    std::istream & is = session.receiveResponse(response);
    std::string dumped;
    Poco::StreamCopier::copyToString(is, dumped);

    if (response.getStatus() != Poco::Net::HTTPResponse::HTTP_OK) {
        throw std::runtime_error(std::format("telegram {} HTTP {}: {}",
            uri,
            static_cast<int>(response.getStatus()),
            dumped));
    }
}

void replyText(std::string const & token, Poco::Int64 chatId, std::string const & text)
{
    Poco::JSON::Object o;
    o.set("chat_id", chatId);
    o.set("text", text);
    tgHttpsPost(token, "/sendMessage", o);
}

std::unique_ptr<Poco::Data::Session> makePgSession()
{
    std::string const host = envReq("PSQL_HOST");
    std::string const port = Poco::Environment::has("PSQL_PORT") ? Poco::Environment::get("PSQL_PORT") : "5432";
    std::string const db = envReq("POSTGRES_DB");
    std::string const user = envReq("POSTGRES_USER");
    std::string const pass = envReq("POSTGRES_PASSWORD");

    std::string cs = std::format("host={} port={} dbname={} user={} password={}",
        host, port, db, user, pass);
    return std::make_unique<Poco::Data::Session>("PostgreSQL", cs);
}

/// /link login или /link@regatta_tracker_bot login
std::optional<std::string> parseLinkLogin(std::string text)
{
    Poco::trimInPlace(text);
    if (text.rfind("/link", 0) != 0) {
        return std::nullopt;
    }

    std::string rest = text.substr(5);
    Poco::trimInPlace(rest);

    if (not rest.empty() and rest[0] == '@')
    {
        const std::size_t space = rest.find(' ');
        if (space == std::string::npos) {
            return std::nullopt;
        }
        rest = rest.substr(space + 1);
        Poco::trimInPlace(rest);
    }

    if (rest.empty() or rest.find_first_of(" \t\n\r\f\v") != std::string::npos) {
        return std::nullopt;
    }
    return rest;
}

void bindTelegramChat(const std::string & loginTrimmed, Poco::Int64 chatId)
{
    std::unique_ptr<Poco::Data::Session> sess = makePgSession();
    std::string loginCopy = loginTrimmed;
    Poco::Int64 count = 0;
    *sess << "SELECT COUNT(*) FROM users WHERE login = $1",
        Poco::Data::Keywords::into(count),
        Poco::Data::Keywords::use(loginCopy),
        Poco::Data::Keywords::now;

    if (count != 1) {
        throw std::runtime_error("пользователь с таким логином не найден");
    }

    *sess << "UPDATE users SET tg_chat_id = $1 WHERE login = $2",
        Poco::Data::Keywords::use(chatId),
        Poco::Data::Keywords::use(loginCopy),
        Poco::Data::Keywords::now;
}

} // namespace

int main()
try
{
    RGT::Bot::readDotEnv();

    Poco::Net::initializeSSL();
    Poco::Data::PostgreSQL::Connector::registerConnector();

    const std::string token = envReq("TELEGRAM_BOT_TOKEN");

    {
        auto me = tgHttpsGet(token, "/getMe");
        Poco::JSON::Parser parser;
        Poco::JSON::Object::Ptr r = parser.parse(me).extract<Poco::JSON::Object::Ptr>();
        if (not r->get("ok").convert<bool>()) {
            throw std::runtime_error(me);
        }
        std::cerr << "telegram-bot: ok " << me << '\n' << std::flush;
    }

    ensureLongPolling(token);

    std::cerr << "\nПривязка чата:\n"
                 "  /link <login>\n";
    std::cerr << "Для отправки отчётов login должен совпасть с логином в Regatta Tracker.\n"
                 "Ожидаю сообщения (long polling)...\n\n"
              << std::flush;

    Poco::Int64 offset = 0;

    for (;;)
    {
        std::string const url = "/getUpdates?offset=" + std::to_string(offset)
            + "&timeout=25&allowed_updates=%5B%22message%22%5D";
        std::string resp;
        try {
            resp = tgHttpsGet(token, url);
        }
        catch (const Poco::Exception & e)
        {
            std::cerr << "getUpdates failed: " << e.displayText() << '\n';
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }
        catch (const std::exception & e)
        {
            std::cerr << "getUpdates failed: " << e.what() << '\n';
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }

        Poco::JSON::Parser parser;
        auto rootAny = parser.parse(resp);
        Poco::JSON::Object::Ptr root = rootAny.extract<Poco::JSON::Object::Ptr>();
        if (not root->get("ok").convert<bool>()) {
            std::cerr << "telegram-bot: getUpdates not ok: " << resp << '\n' << std::flush;
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }

        Poco::JSON::Array::Ptr array = root->getArray("result");
        for (std::size_t i = 0; i < array->size(); ++i)
        {
            Poco::JSON::Object::Ptr upd = array->getObject(static_cast<unsigned int>(i));

            offset = upd->getValue<Poco::Int64>("update_id") + 1;

            if (not upd->has("message")) {
                continue;
            }

            Poco::JSON::Object::Ptr msg = upd->getObject("message");
            if (not msg->has("text")) {
                continue;
            }

            Poco::JSON::Object::Ptr chat = msg->getObject("chat");
            Poco::Int64 chatId = chat->getValue<Poco::Int64>("id");
            std::string text = msg->getValue<std::string>("text");
            std::cerr << std::format("telegram-bot: message chat={} text={}\n", chatId, text) << std::flush;

            if (text == "/start" or text.rfind("/start@", 0) == 0)
            {
                replyText(token, chatId,
                    "Привет. Я бот уведомлений Regatta Tracker.\n\n"
                    "Чтобы получать сообщения об отчётах по гонкам:\n"
                    "/link ваш_логин\n");
                continue;
            }

            std::optional<std::string> login = parseLinkLogin(text);
            if (not login.has_value()) {
                replyText(token, chatId,
                    "Команды: /start, /link <login>");
                continue;
            }

            try {
                bindTelegramChat(*login, chatId);
            }
            catch (const std::exception & e)
            {
                std::cerr << std::format("telegram-bot: bind failed: {}\n", e.what()) << std::flush;
                replyText(token, chatId,
                    std::format("БД: {}", e.what()));
                continue;
            }

            std::cerr << std::format("telegram-bot: linked login={} chat={}\n", *login, chatId) << std::flush;
            replyText(token, chatId,
                std::format("Чат привязан к пользователю «{}». Когда для гонки появится отчёт, здесь будет уведомление.", *login));
        }
    }

    return 0;
}
catch (std::exception const & e)
{
    std::cerr << e.what() << '\n';
    return 1;
}
