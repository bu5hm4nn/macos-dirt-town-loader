#pragma once
#include "services.hpp"
#include "imgui.h"
#include "modloader.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

namespace dtm::inspector {
// This view deliberately owns only values. A paused frame has no site pointer.
struct Sample {
    size_t slot;
    bool controlled;
    std::string name;
    double xyz[3]{},distance{};
    float forward[3]{};
};
struct View {
    bool open=false;
    char filter[96]{};
    size_t selected=SIZE_MAX;
    std::vector<Sample> rows;
    double last=0;
    void close() { open=false; rows.clear(); selected=SIZE_MAX; }
    void capture(uintptr_t site,const MLApi* api,double now) {
        if (!open) return;
        size_t count=0;
        auto machines=ml_machines(site,&count);
        auto player=ml_controlled(site);
        if (!api || !api->MachineName || !machines || count>4096 || !player ||
            std::find(machines,machines+count,player)==machines+count) { close(); return; }
        double origin[3]{}; ml_pose(player,origin);
        rows.clear(); last=now;
        for (size_t i=0;i<count;++i) {
            char name[201]{};
            if (!machines[i] || !api->MachineName(machines[i],name,sizeof name)) continue;
            Sample row{i,machines[i]==player,name};
            ml_pose(machines[i],row.xyz); ml_forward(machines[i],row.forward);
            row.distance=std::hypot(row.xyz[0]-origin[0],row.xyz[2]-origin[2]);
            rows.push_back(std::move(row));
        }
    }
    void draw(double now) {
        if (!open) return;
        if (now-last>.5) {close();return;}
        ImGui::SetNextWindowSize({540,410},ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Machine inspector###dtminspector",&open,ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::Text("8bc760ee0dcf  |  %zu machines  |  read only",rows.size());
            ImGui::InputText("Filter",filter,sizeof filter);
            for (auto& row:rows) if (row.slot==selected) {
                ImGui::Text("#%zu   X %.2f   Y %.2f   Z %.2f",row.slot+1,row.xyz[0],row.xyz[1],row.xyz[2]);
                ImGui::Text("Forward: %.3f  %.3f  %.3f",row.forward[0],row.forward[1],row.forward[2]);
            }
            if (ImGui::BeginChild("##list")) for (auto& row:rows) {
                if (*filter && !strcasestr(row.name.c_str(),filter)) continue;
                ImGui::PushID(int(row.slot));
                char label[320];
                snprintf(label,sizeof label,"#%zu  %s%s  (%.1f m)",row.slot+1,row.name.c_str(),row.controlled?" (you)":"",row.distance);
                if (ImGui::Selectable(label,selected==row.slot)) selected=row.slot;
                ImGui::PopID();
            }
            ImGui::EndChild();
        }
        ImGui::End();
        if (open) ml_free_mouse(); else close();
    }
};
inline View view;
}
