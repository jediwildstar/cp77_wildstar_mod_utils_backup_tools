#include "Json.hpp"

#include <cstdlib>

namespace BackupTools::Json
{
const Value* Value::Get(const std::string& aKey) const
{
    for (const auto& [key, value] : object)
        if (key == aKey)
            return &value;
    return nullptr;
}

namespace
{
struct Reader
{
    const std::string& text;
    size_t pos = 0;
    std::string error;

    void SkipSpace()
    {
        while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\n' || text[pos] == '\r'))
            pos++;
    }

    bool Fail(const char* aMessage)
    {
        if (error.empty())
            error = std::string(aMessage) + " at " + std::to_string(pos);
        return false;
    }

    static void AppendUtf8(std::string& aOut, unsigned aCode)
    {
        if (aCode < 0x80)
            aOut += static_cast<char>(aCode);
        else if (aCode < 0x800)
        {
            aOut += static_cast<char>(0xC0 | (aCode >> 6));
            aOut += static_cast<char>(0x80 | (aCode & 0x3F));
        }
        else if (aCode < 0x10000)
        {
            aOut += static_cast<char>(0xE0 | (aCode >> 12));
            aOut += static_cast<char>(0x80 | ((aCode >> 6) & 0x3F));
            aOut += static_cast<char>(0x80 | (aCode & 0x3F));
        }
        else
        {
            aOut += static_cast<char>(0xF0 | (aCode >> 18));
            aOut += static_cast<char>(0x80 | ((aCode >> 12) & 0x3F));
            aOut += static_cast<char>(0x80 | ((aCode >> 6) & 0x3F));
            aOut += static_cast<char>(0x80 | (aCode & 0x3F));
        }
    }

    bool ReadHex4(unsigned& aOut)
    {
        if (pos + 4 > text.size())
            return Fail("short \\u escape");
        aOut = 0;
        for (int i = 0; i < 4; i++)
        {
            char c = text[pos++];
            aOut <<= 4;
            if (c >= '0' && c <= '9') aOut |= c - '0';
            else if (c >= 'a' && c <= 'f') aOut |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') aOut |= c - 'A' + 10;
            else return Fail("bad \\u escape");
        }
        return true;
    }

    bool ReadString(std::string& aOut)
    {
        if (text[pos] != '"')
            return Fail("expected a string");
        pos++;
        while (pos < text.size())
        {
            char c = text[pos++];
            if (c == '"')
                return true;
            if (c != '\\')
            {
                aOut += c;
                continue;
            }
            if (pos >= text.size())
                break;
            char e = text[pos++];
            switch (e)
            {
            case '"': aOut += '"'; break;
            case '\\': aOut += '\\'; break;
            case '/': aOut += '/'; break;
            case 'b': aOut += '\b'; break;
            case 'f': aOut += '\f'; break;
            case 'n': aOut += '\n'; break;
            case 'r': aOut += '\r'; break;
            case 't': aOut += '\t'; break;
            case 'u':
            {
                unsigned code = 0;
                if (!ReadHex4(code))
                    return false;
                if (code >= 0xD800 && code < 0xDC00 && pos + 6 <= text.size() && text[pos] == '\\' && text[pos + 1] == 'u')
                {
                    pos += 2;
                    unsigned low = 0;
                    if (!ReadHex4(low))
                        return false;
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                }
                AppendUtf8(aOut, code);
                break;
            }
            default: return Fail("bad escape");
            }
        }
        return Fail("unterminated string");
    }

    bool ReadValue(Value& aOut, int aDepth)
    {
        if (aDepth > 64)
            return Fail("too deep");
        SkipSpace();
        if (pos >= text.size())
            return Fail("unexpected end");
        char c = text[pos];
        if (c == '{')
        {
            aOut.type = Value::Type::Object;
            pos++;
            SkipSpace();
            if (pos < text.size() && text[pos] == '}')
            {
                pos++;
                return true;
            }
            while (true)
            {
                SkipSpace();
                std::string key;
                if (pos >= text.size() || !ReadString(key))
                    return Fail("expected a key");
                SkipSpace();
                if (pos >= text.size() || text[pos] != ':')
                    return Fail("expected ':'");
                pos++;
                aOut.object.emplace_back(std::move(key), Value{});
                if (!ReadValue(aOut.object.back().second, aDepth + 1))
                    return false;
                SkipSpace();
                if (pos < text.size() && text[pos] == ',')
                {
                    pos++;
                    continue;
                }
                if (pos < text.size() && text[pos] == '}')
                {
                    pos++;
                    return true;
                }
                return Fail("expected ',' or '}'");
            }
        }
        if (c == '[')
        {
            aOut.type = Value::Type::Array;
            pos++;
            SkipSpace();
            if (pos < text.size() && text[pos] == ']')
            {
                pos++;
                return true;
            }
            while (true)
            {
                aOut.array.emplace_back();
                if (!ReadValue(aOut.array.back(), aDepth + 1))
                    return false;
                SkipSpace();
                if (pos < text.size() && text[pos] == ',')
                {
                    pos++;
                    continue;
                }
                if (pos < text.size() && text[pos] == ']')
                {
                    pos++;
                    return true;
                }
                return Fail("expected ',' or ']'");
            }
        }
        if (c == '"')
        {
            aOut.type = Value::Type::String;
            return ReadString(aOut.string);
        }
        if (text.compare(pos, 4, "true") == 0)
        {
            aOut.type = Value::Type::Bool;
            aOut.boolean = true;
            pos += 4;
            return true;
        }
        if (text.compare(pos, 5, "false") == 0)
        {
            aOut.type = Value::Type::Bool;
            pos += 5;
            return true;
        }
        if (text.compare(pos, 4, "null") == 0)
        {
            pos += 4;
            return true;
        }
        const char* start = text.c_str() + pos;
        char* end = nullptr;
        double number = std::strtod(start, &end);
        if (end == start)
            return Fail("unexpected character");
        aOut.type = Value::Type::Number;
        aOut.number = number;
        pos += end - start;
        return true;
    }
};
} // namespace

bool Parse(const std::string& aText, Value& aOut, std::string* aError)
{
    Reader reader{aText, 0, {}};
    // UTF-8 BOM
    if (aText.compare(0, 3, "\xEF\xBB\xBF") == 0)
        reader.pos = 3;
    bool ok = reader.ReadValue(aOut, 0);
    if (ok)
    {
        reader.SkipSpace();
        if (reader.pos != aText.size())
            ok = reader.Fail("trailing content");
    }
    if (!ok && aError)
        *aError = reader.error;
    return ok;
}
} // namespace BackupTools::Json
