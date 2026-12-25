#include "LanguageManager.h"
#include <QMap>

static Lang s_current = Lang::ZH_TW;

Lang LanguageManager::current() {
    return s_current;
}

void LanguageManager::setCurrent(Lang lang) {
    s_current = lang;
}

QString LanguageManager::toString(Lang lang) {
    switch (lang) {
        case Lang::EN: return "EN";
        case Lang::ZH_CN: return "ZH_CN";
        case Lang::ZH_TW:
        default: return "ZH_TW";
    }
}

Lang LanguageManager::fromString(const QString& value) {
    if (value == "EN") return Lang::EN;
    if (value == "ZH_CN") return Lang::ZH_CN;
    return Lang::ZH_TW;
}

QString LanguageManager::tr(const QString& key) {
    static const QMap<QString, QMap<Lang, QString>> table = {
        {"search", {
            {Lang::ZH_TW, "搜尋主機 / IP"},
            {Lang::ZH_CN, "搜索主机 / IP"},
            {Lang::EN, "Search host / IP"}
        }},
        {"add", {
            {Lang::ZH_TW, "+ 添加"},
            {Lang::ZH_CN, "+ 添加"},
            {Lang::EN, "+ Add"}
        }},
        {"refresh", {
            {Lang::ZH_TW, "刷新"},
            {Lang::ZH_CN, "刷新"},
            {Lang::EN, "Refresh"}
        }},
        {"settings", {
            {Lang::ZH_TW, "設定"},
            {Lang::ZH_CN, "设置"},
            {Lang::EN, "Settings"}
        }},
        {"local", {
            {Lang::ZH_TW, "本機"},
            {Lang::ZH_CN, "本机"},
            {Lang::EN, "This PC"}
        }},
        {"online", {
            {Lang::ZH_TW, "局域網主機"},
            {Lang::ZH_CN, "局域网主机"},
            {Lang::EN, "LAN Hosts"}
        }},
        {"no_hosts", {
            {Lang::ZH_TW, "等待發現中，請確保同網絡"},
            {Lang::ZH_CN, "等待发现中，请确保同网络"},
            {Lang::EN, "Waiting... check same network"}
        }},
        {"password", {
            {Lang::ZH_TW, "密碼"},
            {Lang::ZH_CN, "密码"},
            {Lang::EN, "Password"}
        }},
        {"remember", {
            {Lang::ZH_TW, "記住"},
            {Lang::ZH_CN, "记住"},
            {Lang::EN, "Remember"}
        }},
        {"exit_connection", {
            {Lang::ZH_TW, "退出連接"},
            {Lang::ZH_CN, "退出连接"},
            {Lang::EN, "Exit Connection"}
        }},
        {"disconnect", {
            {Lang::ZH_TW, "斷開連接"},
            {Lang::ZH_CN, "断开连接"},
            {Lang::EN, "Disconnect"}
        }},
        {"window", {
            {Lang::ZH_TW, "窗口模式"},
            {Lang::ZH_CN, "窗口模式"},
            {Lang::EN, "Window"}
        }},
        {"fullscreen", {
            {Lang::ZH_TW, "全螢幕"},
            {Lang::ZH_CN, "全屏"},
            {Lang::EN, "Fullscreen"}
        }},
        {"resolution", {
            {Lang::ZH_TW, "解析度"},
            {Lang::ZH_CN, "分辨率"},
            {Lang::EN, "Resolution"}
        }},
        {"fps", {
            {Lang::ZH_TW, "幀率"},
            {Lang::ZH_CN, "帧率"},
            {Lang::EN, "FPS"}
        }},
        {"quality", {
            {Lang::ZH_TW, "畫質"},
            {Lang::ZH_CN, "画质"},
            {Lang::EN, "Quality"}
        }},
        {"fluent", {
            {Lang::ZH_TW, "流暢"},
            {Lang::ZH_CN, "流畅"},
            {Lang::EN, "Fluent"}
        }},
        {"clear", {
            {Lang::ZH_TW, "清晰"},
            {Lang::ZH_CN, "清晰"},
            {Lang::EN, "Clear"}
        }},
        {"custom", {
            {Lang::ZH_TW, "自訂"},
            {Lang::ZH_CN, "自定义"},
            {Lang::EN, "Custom"}
        }},
        {"file_transfer", {
            {Lang::ZH_TW, "檔案傳輸"},
            {Lang::ZH_CN, "文件传输"},
            {Lang::EN, "File Transfer"}
        }},
        {"clipboard", {
            {Lang::ZH_TW, "剪貼簿同步"},
            {Lang::ZH_CN, "剪贴板同步"},
            {Lang::EN, "Clipboard Sync"}
        }},
        {"audio", {
            {Lang::ZH_TW, "音效"},
            {Lang::ZH_CN, "音频"},
            {Lang::EN, "Audio"}
        }}
    };

    auto it = table.find(key);
    if (it != table.end()) {
        auto value = it->find(s_current);
        if (value != it->end()) return *value;
    }
    return key;
}
