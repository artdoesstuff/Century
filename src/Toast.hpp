#pragma once

#include "imgui.h"

#include <string>
#include <vector>

enum class ToastType { Info, Success, Warning, Error };

struct Toast {
    std::string msg;
    ToastType   type = ToastType::Info;
    float       ttl  = 3.0f;
};

struct ToastSystem {
    std::vector<Toast> toasts;

    void push(const std::string& msg, ToastType type = ToastType::Info, float ttl = 3.0f) {
        toasts.push_back({msg, type, ttl});
        if (toasts.size() > 6) toasts.erase(toasts.begin());
    }

    void update_and_draw(float dt) {
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 screen = io.DisplaySize;
        float  y = screen.y - 16.0f;

        for (int i = (int)toasts.size()-1; i >= 0; i--) {
            Toast& t = toasts[i];
            t.ttl -= dt;
            if (t.ttl <= 0) { toasts.erase(toasts.begin()+i); continue; }

            const char* icon  = t.type==ToastType::Success ? "(ok)"
                              : t.type==ToastType::Error   ? "(err)"
                              : t.type==ToastType::Warning  ? "(!!)" : "(i)";
            ImVec4 col = t.type==ToastType::Success ? ImVec4(0.24f,0.81f,0.56f,1)
                       : t.type==ToastType::Error   ? ImVec4(0.95f,0.42f,0.42f,1)
                       : t.type==ToastType::Warning  ? ImVec4(0.91f,0.55f,0.23f,1)
                                                     : ImVec4(0.54f,0.58f,0.70f,1);

            std::string label = std::string(icon) + "  " + t.msg;
            ImVec2 text_size  = ImGui::CalcTextSize(label.c_str());
            float  w = text_size.x + 32.0f;
            float  h = text_size.y + 16.0f;

            float alpha = t.ttl < 0.4f ? t.ttl / 0.4f : 1.0f;
            float x = screen.x - w - 16.0f;
            y -= h;

            ImDrawList* dl = ImGui::GetForegroundDrawList();
            dl->AddRectFilled({x, y}, {x+w, y+h},
                              IM_COL32(33,39,58,  (int)(230*alpha)),
                              4.0f);
            dl->AddRectFilled({x, y}, {x+4, y+h},
                              ImGui::ColorConvertFloat4ToU32({col.x,col.y,col.z,(float)alpha}),
                              2.0f);
            dl->AddText({x+14, y+8},
                        IM_COL32(232,234,242,(int)(255*alpha)),
                        label.c_str());
            y -= 6.0f;
        }
    }
};
