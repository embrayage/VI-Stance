"""Build the optional inline-control VISE menu companion from pinned MIT sources."""
from pathlib import Path
import argparse,hashlib,shutil,subprocess,urllib.request,zipfile,io

root=Path(__file__).resolve().parents[1]
revision='0f79f01ef49923bf59066a6fdee36971a5caaba3'
source_sha256='716704890e548b85a2b7ff387d385fbbf5c674c18934d308b4ad167d6857ed49'
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--cmake',default='cmake')
parser.add_argument('--ctest',default='ctest')
parser.add_argument('--source-archive',type=Path)
args=parser.parse_args()
work=root/'work/menu-support';work.mkdir(parents=True,exist_ok=True)
archive=args.source_archive or work/'vise-source.zip'
if not archive.exists():
    req=urllib.request.Request('https://api.github.com/repos/letilav0/VISE/zipball/'+revision,headers={'User-Agent':'VI-Stance-build'})
    archive.write_bytes(urllib.request.urlopen(req,timeout=60).read())
if hashlib.sha256(archive.read_bytes()).hexdigest()!=source_sha256:
    raise RuntimeError('VISE source archive checksum mismatch')
source=work/'source';source.mkdir(exist_ok=True)
with zipfile.ZipFile(io.BytesIO(archive.read_bytes())) as z:
    prefix=z.namelist()[0].split('/')[0]+'/'
    if not (revision[:7] in prefix or revision in prefix): raise RuntimeError('Archive is not the pinned VISE revision')
    for member in z.infolist():
        if member.is_dir(): continue
        dest=(source/member.filename.removeprefix(prefix)).resolve()
        if not dest.is_relative_to(source.resolve()): raise RuntimeError('Unsafe archive path')
        dest.parent.mkdir(parents=True,exist_ok=True);dest.write_bytes(z.read(member))
menu=source/'plugins/vise-menu/src'
def edit(name,old,new,count=1):
    file=menu/name;text=file.read_text(encoding='utf-8')
    if text.count(old)!=count: raise RuntimeError(f'Pinned source mismatch: {name} ({old[:50]})')
    file.write_text(text.replace(old,new),encoding='utf-8',newline='\n')
shutil.copy2(root/'support/inline_controls.hpp',menu/'inline_controls.hpp')
edit('plugin_entry.cpp','extern "C" {','extern "C" {\n\nVISE_PLUGIN_EXPORT const ControlsApi* VISE_CALL vise_menu_get_controls_v1() { return vise_menu::controls_api(); }')
edit('plugin_entry.cpp','#include "plugin_menu_registry.hpp"','#include "plugin_menu_registry.hpp"\n#include "inline_controls.hpp"')
edit('trainer.cpp','#include "trainer.hpp"','#include "trainer.hpp"\n#include "inline_controls.hpp"')
control='''if (const auto control = inline_controls().get(h)) {
            MenuRow r{};
            r.kind = RowKind::Adjustment;
            r.label = item_label;
            r.description = item_desc + " Left/Right: adjust. Enter/A: RESET this setting only.";
            r.right_text = control->value;
            r.on_step = [h](int direction) { inline_controls().invoke(h, direction < 0 ? -1 : 1); };
            r.on_activate = [h]() { inline_controls().invoke(h, 0); };
            p.rows.push_back(std::move(r));
            continue;
        }
        if (item.kind == ExtItemKind::Toggle)'''
edit('trainer.cpp','if (item.kind == ExtItemKind::Toggle)',control,2)
edit('menu_ui.hpp','    TextInput,','    TextInput,\n    Adjustment,')
edit('menu_ui.hpp','    std::function<void()> on_activate;','    std::function<void(int)> on_step;\n    std::function<void()> on_activate;')
edit('menu_ui.cpp','    switch (row.kind) {\n        case RowKind::Toggle:', '''    switch (row.kind) {
        case RowKind::Adjustment:
            if (row.on_step) { try { row.on_step(delta); } catch (...) {} }
            emit_feedback(MenuSoundEvent::SliderStep);
            break;
        case RowKind::Toggle:''')
edit('menu_ui.cpp','        case RowKind::Action:\n            if (row.on_activate)', '        case RowKind::Adjustment:\n        case RowKind::Action:\n            if (row.on_activate)')
edit('menu_ui.cpp','                switch (row.kind) {\n                    case RowKind::Submenu:\n',
'''                switch (row.kind) {
                    case RowKind::Adjustment:
                        right_reserve = 110.0f * ui_scale + scroll_reserve + f_body->CalcTextSizeA(body_size * 0.9f, FLT_MAX, 0.0f, row.right_text.c_str()).x;
                        break;
                    case RowKind::Submenu:
''')
edit('menu_ui.cpp','                switch (row.kind) {\n                    case RowKind::Submenu: {',
'''                switch (row.kind) {
                    case RowKind::Adjustment: {
                        const float unit = ui_scale;
                        const float box_h = row_h * 0.68f;
                        const float minus_x = right_edge - 36.0f * unit;
                        const float plus_x = right_edge - 10.0f * unit;
                        const float reset_x = right_edge - 73.0f * unit;
                        const ImU32 ink = is_sel ? IM_COL32(18, 30, 48, 255) : IM_COL32(220, 232, 248, 255);
                        const ImU32 border = is_sel ? IM_COL32(30, 50, 80, 90) : IM_COL32(170, 192, 220, 90);
                        for (const float cx : {minus_x, plus_x}) {
                            dl->AddRect(ImVec2(cx - 10*unit, rcy-box_h/2), ImVec2(cx + 10*unit, rcy+box_h/2), border, 2*unit);
                            dl->AddLine(ImVec2(cx-4*unit, rcy), ImVec2(cx+4*unit, rcy), ink, 1.4f*unit);
                        }
                        dl->AddLine(ImVec2(plus_x, rcy-4*unit), ImVec2(plus_x, rcy+4*unit), ink, 1.4f*unit);
                        dl->AddRect(ImVec2(reset_x-22*unit, rcy-box_h/2), ImVec2(reset_x+22*unit, rcy+box_h/2), border, 2*unit);
                        const float fs = body_size * 0.85f;
                        const auto rs = f_body->CalcTextSizeA(fs, FLT_MAX, 0, "RESET");
                        dl->AddText(f_body, fs, ImVec2(reset_x-rs.x/2, rcy-rs.y/2), ink, "RESET");
                        const auto vs = f_body->CalcTextSizeA(fs, FLT_MAX, 0, row.right_text.c_str());
                        dl->AddText(f_body, fs, ImVec2(right_edge-101*unit-vs.x, rcy-vs.y/2), ink, row.right_text.c_str());
                        break;
                    }
                    case RowKind::Submenu: {''')
# A standalone GPU/WARP preview of the same renderer; never starts the game.
preview=source/'plugins/vise-menu/tests/render_preview.cpp'
text=preview.read_text(encoding='utf-8');start=text.index('vise_menu::MenuPage build_sample_page(');end=text.index('void print_usage(',start)
text=text[:start]+'''vise_menu::MenuPage build_sample_page(const std::string& id, int) {
    vise_menu::MenuPage p;p.id=id;p.subtitle="VI-Stance";
    const char* labels[]={"Front ride height","Front camber","Front width","Rear ride height","Rear camber","Rear width"};
    const char* values[]={"-50 mm","-1.2 deg","20 mm","-25 mm","-0.8 deg","45 mm"};
    for(unsigned i=0;i<6;++i) {
        vise_menu::MenuRow r;r.kind=vise_menu::RowKind::Adjustment;r.label=labels[i];
        r.right_text=values[i];
        r.description="Left/Right: adjust. Enter/A: RESET this setting only. Camber: 0.1-degree steps.";
        p.rows.push_back(std::move(r));
    }
    for(const char* label:{"Save this vehicle's profile","Reload profile","Reset all six adjustments","Delete profile"}) {
        vise_menu::MenuRow r;r.label=label;p.rows.push_back(std::move(r));
    }
    return p;
}

'''+text[end:]
text=text.replace('for (int step = 0; step < 5; ++step)','for (int step = 0; step < 1; ++step)')
preview.write_text(text,encoding='utf-8',newline='\n')
build_source=work/'cmake';build_source.mkdir(exist_ok=True)
shutil.copy2(root/'support/companion.CMakeLists.txt',build_source/'CMakeLists.txt')
build=root/'build/menu-support'
subprocess.run([args.cmake,'-S',str(build_source),'-B',str(build),'-G','Visual Studio 17 2022','-A','x64',
                '-DVISE_SOURCE='+source.as_posix(),'-DSTANCE_SOURCE='+root.as_posix()],check=True)
subprocess.run([args.cmake,'--build',str(build),'--config','Release','--parallel','2'],check=True)
subprocess.run([args.ctest,'--test-dir',str(build),'-C','Release','--output-on-failure','--no-tests=error'],check=True)
binary=build/'menu/Release/vise-menu.asi'
print('Companion:',binary,'SHA256:',hashlib.sha256(binary.read_bytes()).hexdigest())
