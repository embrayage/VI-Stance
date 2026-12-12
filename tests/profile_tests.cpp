#include <vi_stance/profile.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace vi_stance;

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template<class Fn> void rejected(Fn&& fn, const char* message) {
    bool threw = false;
    try { fn(); } catch (const std::exception&) { threw = true; }
    check(threw, message);
}
void write(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    if (!out) throw std::runtime_error("Cannot prepare test fixture");
}
std::string read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
struct TestDirectory {
    std::filesystem::path path;
    ~TestDirectory() {
        std::error_code ignored;
        const auto parent = std::filesystem::weakly_canonical(path.parent_path(), ignored);
        if (ignored) return;
        const auto temp = std::filesystem::weakly_canonical(std::filesystem::temp_directory_path(), ignored);
        if (ignored || parent != temp || !path.filename().string().starts_with("vi-stance-profiles-")) return;
        std::filesystem::remove_all(path, ignored);
    }
};
}

int main() {
    try {
        const VehicleIdentity a{0x0123456789abcdefULL, "abc123"};
        const VehicleIdentity b{0x0123456789abcdefULL, "ABC124"};
        const VehicleIdentity c{0xfedcba9876543210ULL, "ABC123"};
        check(normalize_identity(a).plate == "ABC123", "ASCII case normalization");
        check(normalize_identity({1, " ab 12 "}).plate == "AB 12", "Trim edges, keep interior spaces");
        check(profile_key(a) == "0123456789abcdef__414243313233.ini", "Stable collision-free filename");
        check(profile_key(a) == profile_key({a.model, " ABC123 "}), "Padding and case share one identity");
        check(profile_key(a) != profile_key(b), "Separate plates on same model");
        check(profile_key(a) != profile_key(c), "Separate models with same plate");
        check(profile_key({1,"AB12"}) != profile_key({1,"AB 12"}), "Interior spaces remain significant");
        check(profile_key({1,"A"}) != profile_key({1,"AA"}), "Plate bytes have unambiguous length");
        for (const std::string& plate : std::vector<std::string>{"", "        ", "123456789", "../ABC", "AB/12", "AB\\12", "A:B", "A\tB", "A\nB", std::string("A\0B",3), std::string("A\xff",2)}) {
            rejected([&] { (void)profile_key({1,plate}); }, "Reject invalid plate without fallback");
        }
        rejected([] { (void)profile_key({0,"ABC"}); }, "Reject missing model");
        validate_profile({-200,200,-200,200});
        validate_profile({200,-200,200,-200});
        validate_profile({0,0,0,0,-150,150});
        validate_profile({0,0,0,0,150,-150});
        validate_profile({0,0,0,0,0,0,75,120,150,75});
        for(const Profile p:std::vector<Profile>{{0,0,0,0,0,0,74,100,100,100},{0,0,0,0,0,0,121,100,100,100},{0,0,0,0,0,0,100,121,100,100},
                {0,0,0,0,0,0,100,100,74,100},{0,0,0,0,0,0,100,100,100,151}})
            rejected([&]{validate_profile(p);},"Reject invalid wheel scales independently");
        for(const Profile p:std::vector<Profile>{{0,0,0,0,-151,0},{0,0,0,0,151,0},{0,0,0,0,0,-151},{0,0,0,0,0,151}})
            rejected([&]{validate_profile(p);},"Reject camber outside degree limits");
        for (const Profile p : std::vector<Profile>{{-201,0,0,0},{201,0,0,0},{0,-201,0,0},{0,201,0,0},{0,0,-201,0},{0,0,201,0},{0,0,0,-201},{0,0,0,201}}) {
            rejected([&] { validate_profile(p); }, "Reject out-of-range adjustment");
        }

        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        TestDirectory temporary{std::filesystem::temp_directory_path()/std::filesystem::path("vi-stance-profiles-"+std::to_string(nonce))};
        ProfileStore store(temporary.path);
        check(!store.load(a).has_value(), "Absent directory/file is not an error");
        rejected([&] { (void)store.load({1,""}); }, "Load rejects invalid identity");
        rejected([&] { store.save({0,"ABC"},{}); }, "Save rejects invalid identity");
        rejected([&] { (void)store.erase({1,"../"}); }, "Erase rejects traversal");
        check(!std::filesystem::exists(temporary.path), "Invalid operations do not create a directory");
        store.save(a, Profile::symmetric(-35,20));
        store.save(b, Profile::symmetric(15,-10));
        store.save(c, Profile::symmetric(-5,60));
        check(store.load(a) == Profile::symmetric(-35,20), "First profile round trip");
        check(store.load(b) == Profile::symmetric(15,-10), "Same-model second plate stays separate");
        check(store.load(c) == Profile::symmetric(-5,60), "Same-plate second model stays separate");
        check(store.load({a.model,"ABC123"}) == Profile::symmetric(-35,20), "Canonical identity round trip");
        const std::string legacy="schema=1\nmodel=0123456789abcdef\nplate_hex=414243313233\nheight_mm=-35\ntrack_width_mm=20\n";
        write(store.path_for(a),legacy);
        check(store.load(a)==Profile{-35,-35,20,20},"Legacy values must apply to both axles");
        check(read(store.path_for(a))==legacy,"Legacy read must not rewrite a user profile");
        const std::string schema2="schema=2\nmodel=0123456789abcdef\nplate_hex=414243313233\nfront_height_mm=-25\nrear_height_mm=15\nfront_track_width_mm=40\nrear_track_width_mm=-10\n";
        write(store.path_for(a),schema2);
        check(store.load(a)==Profile{-25,15,40,-10,0,0},"Schema 2 must default camber to zero");
        check(read(store.path_for(a))==schema2,"Schema 2 read must not rewrite a user profile");
        const auto schema3=std::string("schema=3\n")+schema2.substr(schema2.find('\n')+1)+"front_camber_tenths=-35\nrear_camber_tenths=20\n";
        write(store.path_for(a),schema3);
        check(store.load(a)==Profile{-25,15,40,-10,-35,20,100,100,100,100},"Schema 3 must default diameter/width to 100 percent");
        check(read(store.path_for(a))==schema3,"Schema 3 load must not rewrite a personal profile");
        store.save(a,{-25,15,40,-10,-35,20,110,95,125,90});
        check(store.load(a)==Profile{-25,15,40,-10,-35,20,110,95,125,90},"Ten independent axle values must survive a round trip");
        const auto independent=read(store.path_for(a));
        check(independent.starts_with("schema=4\n"),"Explicit save must upgrade schema");
        check(independent.find("\nheight_mm=")==std::string::npos,"Do not retain ambiguous global keys");
        auto oversized=independent;
        oversized.replace(oversized.find("front_wheel_diameter_percent=110"),std::string("front_wheel_diameter_percent=110").size(),"front_wheel_diameter_percent=150");
        oversized.replace(oversized.find("rear_wheel_diameter_percent=95"),std::string("rear_wheel_diameter_percent=95").size(),"rear_wheel_diameter_percent=121");
        write(store.path_for(a),oversized);
        check(store.load(a)==Profile{-25,15,40,-10,-35,20,120,120,125,90},"Legacy saved diameter must cap both axles without losing other settings");
        check(read(store.path_for(a))==oversized,"Clamped legacy diameter read rewrote personal profile");
        store.save(a,*store.load(a));
        check(read(store.path_for(a)).find("front_wheel_diameter_percent=120\n")!=std::string::npos,"Explicit Save did not persist capped diameter");
        const std::vector<std::string> bad_axles={
            independent+"front_height_mm=0\n", // Duplicate.
            independent+"height_mm=0\n", // Mixed schemas.
            schema2+"front_camber_tenths=0\n", // Camber is not optional in old schemas.
            independent.substr(0,independent.find("rear_camber_tenths=")), // Missing rear camber.
            independent+"front_camber_tenths=0\n", // Duplicate camber.
            schema3+"front_wheel_diameter_percent=110\n", // Mixed schema.
            independent.substr(0,independent.find("rear_wheel_width_percent=")), // Missing dimension.
            independent+"front_wheel_width_percent=100\n", // Duplicate dimension.
            std::string("schema=4\n")+schema3.substr(schema3.find('\n')+1)+"front_wheel_diameter_percent=74\nrear_wheel_diameter_percent=100\nfront_wheel_width_percent=100\nrear_wheel_width_percent=100\n",
            std::string("schema=4\n")+schema3.substr(schema3.find('\n')+1)+"front_wheel_diameter_percent=151\nrear_wheel_diameter_percent=100\nfront_wheel_width_percent=100\nrear_wheel_width_percent=100\n",
            std::string("schema=4\n")+schema3.substr(schema3.find('\n')+1)+"front_wheel_diameter_percent=100\nrear_wheel_diameter_percent=100\nfront_wheel_width_percent=100\nrear_wheel_width_percent=151\n",
            schema2.substr(schema2.find('\n')+1).insert(0,"schema=3\n")+"front_camber_tenths=-151\nrear_camber_tenths=0\n",
            schema2.substr(schema2.find('\n')+1).insert(0,"schema=3\n")+"front_camber_tenths=0\nrear_camber_tenths=151\n",
            schema2.substr(schema2.find('\n')+1).insert(0,"schema=3\n")+"front_camber_tenths=0.5\nrear_camber_tenths=0\n",
            "schema=2\nmodel=0123456789abcdef\nplate_hex=414243313233\nfront_height_mm=0\nfront_track_width_mm=0\nrear_track_width_mm=0\n", // Missing rear height.
            "schema=2\nmodel=0123456789abcdef\nplate_hex=414243313233\nfront_height_mm=0\nrear_height_mm=201\nfront_track_width_mm=0\nrear_track_width_mm=0\n",
            "schema=2\nmodel=0123456789abcdef\nplate_hex=414243313233\nfront_height_mm=0\nrear_height_mm=0\nfront_track_width_mm=0\nrear_track_width_mm=-201\n"
        };
        for(const auto& text:bad_axles) {
            write(store.path_for(a),text);
            rejected([&]{(void)store.load(a);},"Malformed axle profile must not default an axle");
            check(read(store.path_for(a))==text,"Rejected axle profile was rewritten");
        }
        store.save(a, Profile::symmetric(-40,30));
        check(store.load(a) == Profile::symmetric(-40,30), "Atomic replace of existing profile");
        check(store.load(b) == Profile::symmetric(15,-10), "Replace leaves other cars unchanged");
        const auto good = read(store.path_for(a));
        rejected([&] { store.save(a,Profile::symmetric(999,0)); }, "Invalid replacement rejected");
        check(read(store.path_for(a)) == good, "Rejected replacement preserves prior bytes");

        const std::vector<std::string> corrupt = {
            "", good.substr(0,good.size()-1), good+"height_mm=0\n", good+"unknown=0\n",
            "schema=3\nmodel=0123456789abcdef\nplate_hex=414243313233\nheight_mm=0\ntrack_width_mm=0\n",
            "schema=1\nmodel=0123456789abcdef\nplate_hex=414243313233\nheight_mm=0\n",
            "schema=1\nmodel=0123456789abcdee\nplate_hex=414243313233\nheight_mm=0\ntrack_width_mm=0\n",
            "schema=1\nmodel=0123456789abcdef\nplate_hex=414243313234\nheight_mm=0\ntrack_width_mm=0\n",
            "schema=1\nmodel=0123456789abcdef\nplate_hex=414243313233\nheight_mm=0.5\ntrack_width_mm=0\n",
            "schema=1\nmodel=0123456789abcdef\nplate_hex=414243313233\nheight_mm=999999999999999\ntrack_width_mm=0\n",
            "schema=1\nmodel=0123456789abcdef\nplate_hex=414243313233\nheight_mm=0\ntrack_width_mm=-201\n",
            good+std::string("\0\n",2), std::string(4097,'x')+"\n", good+"broken\n"
        };
        for (const auto& text : corrupt) {
            write(store.path_for(a),text);
            rejected([&] { (void)store.load(a); }, "Malformed profile must not produce defaults");
            check(read(store.path_for(a)) == text, "Rejected load does not rewrite user data");
        }
        store.save(a, Profile::symmetric(-40,30));
        check(store.load(a) == Profile::symmetric(-40,30), "Explicit save can replace a corrupt file");

#ifdef _WIN32
        check(SetFileAttributesW(store.path_for(a).c_str(),FILE_ATTRIBUTE_READONLY)!=0,"Set test read-only attribute");
        rejected([&] { store.save(a,Profile::symmetric(0,0)); }, "Atomic replacement reports a read-only destination");
        check(store.load(a) == Profile::symmetric(-40,30), "Failed rename preserves valid previous profile");
        check(SetFileAttributesW(store.path_for(a).c_str(),FILE_ATTRIBUTE_NORMAL)!=0,"Clear test read-only attribute");
#endif
        for (const auto& item : std::filesystem::directory_iterator(store.directory())) {
            check(item.path().extension()==".ini", "No temporary files left after writes/failures");
        }
        check(store.erase(a), "Erase existing profile");
        check(!store.erase(a), "Repeated erase reports absence");
        check(!store.load(a), "Erased profile absent");
        check(store.load(b) == Profile::symmetric(15,-10), "Erasure isolates the exact car");
        const auto blocked = store.path_for(a);
        std::filesystem::create_directory(blocked);
        rejected([&] { store.save(a,Profile::symmetric(0,0)); }, "Directory collision is not a profile");
        rejected([&] { (void)store.load(a); }, "Do not read directories as profiles");
        rejected([&] { (void)store.erase(a); }, "Do not erase a directory through profile API");
        std::filesystem::remove(blocked);
        std::error_code symlink_error;
        std::filesystem::create_symlink(store.path_for(b),blocked,symlink_error);
        if (!symlink_error) {
            rejected([&] { (void)store.load(a); }, "Do not follow a profile symlink");
            rejected([&] { store.save(a,Profile::symmetric(0,0)); }, "Do not overwrite a profile symlink");
            rejected([&] { (void)store.erase(a); }, "Do not erase a profile symlink");
        }
        std::cout << "PASS: identity isolation, strict parsing, round trips, atomic replace/failure, erase; no game/GPU\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
