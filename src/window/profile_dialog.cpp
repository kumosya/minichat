#include "modal.h"
#include "window.h"

#include <commctrl.h>

#include <ctime>
#include <utility>
#include <vector>

namespace {
enum ControlIdZjx {
    IdNicknameZjx = 101,
    IdBirthZjx,
    IdCountryZjx,
    IdProvinceZjx,
    IdCityZjx,
    IdSaveZjx,
    IdCancelZjx
};

struct RegionZjx {
    std::wstring country;
    std::vector<std::pair<std::wstring, std::vector<std::wstring>>> provinces;
};

struct ProfileDialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND nickname = nullptr;
    HWND birth = nullptr;
    HWND country = nullptr;
    HWND province = nullptr;
    HWND city = nullptr;
    HWND provinceLabel = nullptr;
    HWND cityLabel = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    UserZjx current;
    std::string nicknameValue;
    std::int64_t birthValue = 0;
    std::string locationValue;
    std::wstring customCity;
    int initialCountry = 0;
    int initialProvince = 0;
    int initialCity = 0;
    bool accepted = false;
};

const std::vector<RegionZjx>& regions() {
    static const std::vector<RegionZjx> values {
        {L"中国",
            {{L"北京市", {L"东城区", L"西城区", L"朝阳区", L"丰台区", L"石景山区", L"海淀区", L"门头沟区", L"房山区", L"通州区", L"顺义区", L"昌平区", L"大兴区", L"怀柔区", L"平谷区", L"密云区", L"延庆区"}},
            {L"天津市", {L"和平区", L"河东区", L"河西区", L"南开区", L"河北区", L"红桥区", L"东丽区", L"西青区", L"津南区", L"北辰区", L"武清区", L"宝坻区", L"滨海新区", L"宁河区", L"静海区", L"蓟州区"}},
            {L"上海市", {L"黄浦区", L"徐汇区", L"长宁区", L"静安区", L"普陀区", L"虹口区", L"杨浦区", L"闵行区", L"宝山区", L"嘉定区", L"浦东新区", L"金山区", L"松江区", L"青浦区", L"奉贤区", L"崇明区"}},
            {L"重庆市", {L"万州区", L"涪陵区", L"渝中区", L"大渡口区", L"沙坪坝区",
                L"九龙坡区", L"南岸区", L"北碚区", L"綦江区", L"大足区", L"巴南区",
                L"黔江区", L"长寿区", L"江津区", L"合川区", L"永川区", L"南川区",
                L"璧山区", L"铜梁区", L"潼南区", L"荣昌区", L"开州区", L"梁平区", L"武隆区", L"两江新区"}},
            {L"河北省", {L"石家庄市", L"唐山市", L"秦皇岛市", L"邯郸市", L"邢台市", L"保定市", L"张家口市", L"承德市", L"沧州市", L"廊坊市", L"衡水市"}},
            {L"山西省", {L"太原市", L"大同市", L"阳泉市", L"长治市", L"晋城市", L"朔州市", L"晋中市", L"运城市", L"忻州市", L"临汾市", L"吕梁市"}},
            {L"内蒙古自治区", {L"呼和浩特市", L"包头市", L"乌海市", L"赤峰市", L"通辽市", L"鄂尔多斯市", L"呼伦贝尔市", L"巴彦淖尔市", L"乌兰察布市", L"兴安盟", L"锡林郭勒盟", L"阿拉善盟"}},
            {L"辽宁省", {L"沈阳市", L"大连市", L"鞍山市", L"抚顺市", L"本溪市", L"丹东市", L"锦州市", L"营口市", L"阜新市", L"辽阳市", L"盘锦市", L"铁岭市", L"朝阳市", L"葫芦岛市"}},
            {L"吉林省", {L"长春市", L"吉林市", L"四平市", L"辽源市", L"通化市", L"白山市", L"松原市", L"白城市", L"延边朝鲜族自治州"}},
            {L"黑龙江省", {L"哈尔滨市", L"齐齐哈尔市", L"鸡西市", L"鹤岗市", L"双鸭山市", L"大庆市", L"伊春市", L"佳木斯市", L"七台河市", L"牡丹江市", L"黑河市", L"绥化市", L"大兴安岭地区"}},
            {L"江苏省", {L"南京市", L"无锡市", L"徐州市", L"常州市", L"苏州市", L"南通市", L"连云港市", L"淮安市", L"盐城市", L"扬州市", L"镇江市", L"泰州市", L"宿迁市"}},
            {L"浙江省", {L"杭州市", L"宁波市", L"温州市", L"嘉兴市", L"湖州市", L"绍兴市", L"金华市", L"衢州市", L"舟山市", L"台州市", L"丽水市"}},
            {L"安徽省", {L"合肥市", L"芜湖市", L"蚌埠市", L"淮南市", L"马鞍山市", L"淮北市", L"铜陵市", L"安庆市", L"黄山市", L"滁州市", L"阜阳市", L"宿州市", L"六安市", L"亳州市", L"池州市", L"宣城市"}},
            {L"福建省", {L"福州市", L"厦门市", L"莆田市", L"三明市", L"泉州市", L"漳州市", L"南平市", L"龙岩市", L"宁德市"}},
            {L"江西省", {L"南昌市", L"景德镇市", L"萍乡市", L"九江市", L"新余市", L"鹰潭市", L"赣州市", L"吉安市", L"宜春市", L"抚州市", L"上饶市"}},
            {L"山东省", {L"济南市", L"青岛市", L"淄博市", L"枣庄市", L"东营市", L"烟台市", L"潍坊市", L"济宁市", L"泰安市", L"威海市", L"日照市", L"临沂市", L"德州市", L"聊城市", L"滨州市", L"菏泽市"}},
            {L"河南省", {L"郑州市", L"开封市", L"洛阳市", L"平顶山市", L"安阳市", L"鹤壁市", L"新乡市", L"焦作市", L"濮阳市", L"许昌市", L"漯河市", L"三门峡市", L"南阳市", L"商丘市", L"信阳市", L"周口市", L"驻马店市", L"济源市"}},
            {L"湖北省", {L"武汉市", L"黄石市", L"十堰市", L"宜昌市", L"襄阳市", L"鄂州市", L"荆门市", L"孝感市", L"荆州市", L"黄冈市", L"咸宁市", L"随州市", L"恩施土家族苗族自治州", L"仙桃市", L"潜江市", L"天门市", L"神农架林区"}},
            {L"湖南省", {L"长沙市", L"株洲市", L"湘潭市", L"衡阳市", L"邵阳市", L"岳阳市", L"常德市", L"张家界市", L"益阳市", L"郴州市", L"永州市", L"怀化市", L"娄底市", L"湘西土家族苗族自治州"}},
            {L"广东省", {L"广州市", L"韶关市", L"深圳市", L"珠海市", L"汕头市", L"佛山市", L"江门市", L"湛江市", L"茂名市", L"肇庆市", L"惠州市", L"梅州市", L"汕尾市", L"河源市", L"阳江市", L"清远市", L"东莞市", L"中山市", L"潮州市", L"揭阳市", L"云浮市"}},
            {L"广西壮族自治区", {L"南宁市", L"柳州市", L"桂林市", L"梧州市", L"北海市", L"防城港市", L"钦州市", L"贵港市", L"玉林市", L"百色市", L"贺州市", L"河池市", L"来宾市", L"崇左市"}},
            {L"海南省", {L"海口市", L"三亚市", L"三沙市", L"儋州市"}},
            {L"四川省", {L"成都市", L"自贡市", L"攀枝花市", L"泸州市", L"德阳市", L"绵阳市", L"广元市", L"遂宁市", L"内江市", L"乐山市", L"南充市", L"眉山市", L"宜宾市", L"广安市", L"达州市", L"雅安市", L"巴中市", L"资阳市", L"阿坝藏族羌族自治州", L"甘孜藏族自治州", L"凉山彝族自治州"}},
            {L"贵州省", {L"贵阳市", L"六盘水市", L"遵义市", L"安顺市", L"毕节市", L"铜仁市", L"黔西南布依族苗族自治州", L"黔东南苗族侗族自治州", L"黔南布依族苗族自治州"}},
            {L"云南省", {L"昆明市", L"曲靖市", L"玉溪市", L"保山市", L"昭通市", L"丽江市", L"普洱市", L"临沧市", L"楚雄彝族自治州", L"红河哈尼族彝族自治州", L"文山壮族苗族自治州", L"西双版纳傣族自治州", L"大理白族自治州", L"德宏傣族景颇族自治州", L"怒江傈僳族自治州", L"迪庆藏族自治州"}},
            {L"西藏自治区", {L"拉萨市", L"日喀则市", L"昌都市", L"林芝市", L"山南市", L"那曲市", L"阿里地区"}},
            {L"陕西省", {L"西安市", L"铜川市", L"宝鸡市", L"咸阳市", L"渭南市", L"延安市", L"汉中市", L"榆林市", L"安康市", L"商洛市"}},
            {L"甘肃省", {L"兰州市", L"嘉峪关市", L"金昌市", L"白银市", L"天水市", L"武威市", L"张掖市", L"平凉市", L"酒泉市", L"庆阳市", L"定西市", L"陇南市", L"临夏回族自治州", L"甘南藏族自治州"}},
            {L"青海省", {L"西宁市", L"海东市", L"海北藏族自治州", L"黄南藏族自治州", L"海南藏族自治州", L"果洛藏族自治州", L"玉树藏族自治州", L"海西蒙古族藏族自治州"}},
            {L"宁夏回族自治区", {L"银川市", L"石嘴山市", L"吴忠市", L"固原市", L"中卫市"}},
            {L"新疆维吾尔自治区", {L"乌鲁木齐市", L"克拉玛依市", L"吐鲁番市", L"哈密市", L"昌吉回族自治州", L"博尔塔拉蒙古自治州", L"巴音郭楞蒙古自治州", L"阿克苏地区", L"克孜勒苏柯尔克孜自治州", L"喀什地区", L"和田地区", L"伊犁哈萨克自治州", L"塔城地区", L"阿勒泰地区"}},
            {L"台湾省", {L"台北市", L"新北市", L"桃园市", L"台中市", L"台南市", L"高雄市", L"基隆市", L"新竹市", L"嘉义市"}},
            {L"香港特别行政区", {L"香港"}},
            {L"澳门特别行政区", {L"澳门"}}}
        },
        {L"美国",
         {{L"California", {L"Los Angeles", L"San Francisco", L"San Diego"}},
          {L"New York", {L"New York City", L"Buffalo"}},
          {L"Washington", {L"Seattle", L"Tacoma"}}}},
        {L"日本",
         {{L"东京都", {L"东京"}},
          {L"大阪府", {L"大阪"}},
          {L"京都府", {L"京都"}}}},
        {L"其他", {{L"其他", {L"其他"}}}}
    };
    return values;
}

int scaled(const ProfileDialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

HWND addControl(ProfileDialogStateZjx& state, DWORD exStyle, const wchar_t* type,
                const wchar_t* caption, DWORD style, int x, int y, int width,
                int height, int id) {
    HWND control = CreateWindowExW(
        exStyle, type, caption, WS_CHILD | WS_VISIBLE | style,
        scaled(state, x), scaled(state, y), scaled(state, width), scaled(state, height),
        state.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

using app_internal::windowText;

int comboSelection(HWND combo) {
    const auto selected = SendMessageW(combo, CB_GETCURSEL, 0, 0);
    return selected == CB_ERR ? -1 : static_cast<int>(selected);
}

bool isChinaSelection(const ProfileDialogStateZjx& state) {
    const int country = comboSelection(state.country);
    return country >= 0 && static_cast<std::size_t>(country) < regions().size() &&
           regions()[country].country == L"中国";
}

void updateLocationControls(ProfileDialogStateZjx& state) {
    const bool china = isChinaSelection(state);
    ShowWindow(state.city, china ? SW_SHOW : SW_HIDE);
    ShowWindow(state.cityLabel, china ? SW_SHOW : SW_HIDE);
    SetWindowTextW(state.provinceLabel, china ? L"省份" : L"省份 / 州");
    MoveWindow(state.province, scaled(state, 250), scaled(state, 130),
               scaled(state, china ? 98 : 207), scaled(state, 190), TRUE);
    MoveWindow(state.provinceLabel, scaled(state, 250), scaled(state, 168),
               scaled(state, china ? 98 : 207), scaled(state, 24), TRUE);
}

void populateCities(ProfileDialogStateZjx& state, int preferred = 0) {
    SendMessageW(state.city, CB_RESETCONTENT, 0, 0);
    const int country = comboSelection(state.country);
    const int province = comboSelection(state.province);
    if (country < 0 || province < 0 ||
        static_cast<std::size_t>(country) >= regions().size() ||
        static_cast<std::size_t>(province) >= regions()[country].provinces.size()) return;
    const auto& cities = regions()[country].provinces[province].second;
    for (const auto& city : cities) {
        SendMessageW(state.city, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(city.c_str()));
    }
    if (!state.customCity.empty() && regions()[country].country == L"其他") {
        SendMessageW(state.city, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(state.customCity.c_str()));
        preferred = static_cast<int>(cities.size());
    }
    if (SendMessageW(state.city, CB_GETCOUNT, 0, 0) > 0) {
        SendMessageW(state.city, CB_SETCURSEL, preferred, 0);
    }
}

void populateProvinces(ProfileDialogStateZjx& state, int preferredProvince = 0,
                       int preferredCity = 0) {
    SendMessageW(state.province, CB_RESETCONTENT, 0, 0);
    const int country = comboSelection(state.country);
    if (country < 0 || static_cast<std::size_t>(country) >= regions().size()) return;
    const auto& provinces = regions()[country].provinces;
    for (const auto& province : provinces) {
        SendMessageW(state.province, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(province.first.c_str()));
    }
    if (!provinces.empty()) {
        SendMessageW(state.province, CB_SETCURSEL, preferredProvince, 0);
        populateCities(state, preferredCity);
    }
}

void chooseInitialLocation(ProfileDialogStateZjx& state) {
    std::wstring location = app_internal::wide(state.current.location());
    const std::vector<std::pair<std::wstring, std::wstring>> aliases{
        {L"Shanghai", L"上海市"}, {L"Beijing", L"北京市"},
        {L"Shenzhen", L"深圳市"}, {L"Guangzhou", L"广州市"},
        {L"Hangzhou", L"杭州市"}, {L"Nanjing", L"南京市"},
        {L"Wuhan", L"武汉市"}, {L"Chengdu", L"成都市"}
    };
    for (const auto& alias : aliases) {
        if (location.find(alias.first) != std::wstring::npos) {
            location += L" " + alias.second;
            break;
        }
    }
    for (std::size_t country = 0; country < regions().size() - 1; ++country) {
        for (std::size_t province = 0;
             province < regions()[country].provinces.size(); ++province) {
            const auto& provinceEntry = regions()[country].provinces[province];
            for (std::size_t city = 0; city < provinceEntry.second.size(); ++city) {
                if (location.find(provinceEntry.second[city]) != std::wstring::npos ||
                    location.find(provinceEntry.first) != std::wstring::npos) {
                    state.initialCountry = static_cast<int>(country);
                    state.initialProvince = static_cast<int>(province);
                    state.initialCity = static_cast<int>(city);
                    return;
                }
            }
        }
    }
    state.initialCountry = static_cast<int>(regions().size() - 1);
    state.customCity = location.empty() ? L"其他" : location;
}

void setInitialBirth(ProfileDialogStateZjx& state) {
    const std::time_t timestamp = static_cast<std::time_t>(state.current.birthTimestamp());
    std::tm local{};
    SYSTEMTIME value{2000, 1, 0, 1, 0, 0, 0, 0};
    if (localtime_s(&local, &timestamp) == 0) {
        value.wYear = static_cast<WORD>(local.tm_year + 1900);
        value.wMonth = static_cast<WORD>(local.tm_mon + 1);
        value.wDay = static_cast<WORD>(local.tm_mday);
    }
    SendMessageW(state.birth, DTM_SETSYSTEMTIME, GDT_VALID,
                 reinterpret_cast<LPARAM>(&value));
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<ProfileDialogStateZjx*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<ProfileDialogStateZjx*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        state->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);

    switch (message) {
        case WM_CREATE:
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72),
                                      0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            addControl(*state, 0, L"STATIC", L"昵称", SS_LEFT,
                       28, 28, 100, 30, 0);
            state->nickname = addControl(*state, WS_EX_CLIENTEDGE, L"EDIT",
                app_internal::wide(state->current.nickname()).c_str(), ES_AUTOHSCROLL,
                142, 22, 315, 34, IdNicknameZjx);
            addControl(*state, 0, L"STATIC", L"出生日期", SS_LEFT,
                       28, 82, 100, 30, 0);
            state->birth = addControl(*state, 0, DATETIMEPICK_CLASSW, L"",
                DTS_SHORTDATEFORMAT, 142, 76, 315, 34, IdBirthZjx);
            setInitialBirth(*state);
            addControl(*state, 0, L"STATIC", L"所在地", SS_LEFT,
                       28, 136, 100, 30, 0);
            state->country = addControl(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 142, 130, 98, 190, IdCountryZjx);
            state->province = addControl(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 250, 130, 98, 190, IdProvinceZjx);
            state->city = addControl(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 358, 130, 99, 190, IdCityZjx);
            chooseInitialLocation(*state);
            for (const auto& region : regions()) {
                SendMessageW(state->country, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(region.country.c_str()));
            }
            SendMessageW(state->country, CB_SETCURSEL, state->initialCountry, 0);
            populateProvinces(*state, state->initialProvince, state->initialCity);
            addControl(*state, 0, L"STATIC", L"国家", SS_CENTER,
                       142, 168, 98, 24, 0);
            state->provinceLabel = addControl(*state, 0, L"STATIC", L"省份", SS_CENTER,
                                               250, 168, 98, 24, 0);
            state->cityLabel = addControl(*state, 0, L"STATIC", L"城市", SS_CENTER,
                                           358, 168, 99, 24, 0);
            updateLocationControls(*state);
            addControl(*state, 0, L"BUTTON", L"保存", BS_DEFPUSHBUTTON,
                       142, 220, 120, 38, IdSaveZjx);
            addControl(*state, 0, L"BUTTON", L"取消", 0,
                       282, 220, 120, 38, IdCancelZjx);
            SetFocus(state->nickname);
            return 0;
        case WM_COMMAND:
            if (HIWORD(wParam) == CBN_SELCHANGE && LOWORD(wParam) == IdCountryZjx) {
                state->customCity.clear();
                populateProvinces(*state);
                updateLocationControls(*state);
                return 0;
            }
            if (HIWORD(wParam) == CBN_SELCHANGE && LOWORD(wParam) == IdProvinceZjx) {
                state->customCity.clear();
                populateCities(*state);
                return 0;
            }
            if (LOWORD(wParam) == IdSaveZjx) {
                const std::wstring nickname = windowText(state->nickname);
                SYSTEMTIME date{};
                std::int64_t timestamp = 0;
                if (nickname.empty()) {
                    MessageBoxW(window, L"昵称不能为空。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                if (SendMessageW(state->birth, DTM_GETSYSTEMTIME, 0,
                                 reinterpret_cast<LPARAM>(&date)) != GDT_VALID ||
                    !DateTimeZjx::dateToTimestamp(date.wYear, date.wMonth,
                                                       date.wDay, timestamp) ||
                    timestamp > static_cast<std::int64_t>(std::time(nullptr))) {
                    MessageBoxW(window, L"出生日期无效或晚于今天。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                const std::wstring country = windowText(state->country);
                const std::wstring province = windowText(state->province);
                const bool china = isChinaSelection(*state);
                const std::wstring city = china ? windowText(state->city) : std::wstring{};
                if (country.empty() || province.empty() || (china && city.empty())) {
                    MessageBoxW(window, china ? L"请选择完整的国家、省份和城市。"
                                              : L"请选择完整的国家和省份或州。",
                                L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                state->nicknameValue = app_internal::utf8(nickname);
                state->birthValue = timestamp;
                state->locationValue = app_internal::utf8(
                    china ? country + L" / " + province + L" / " + city
                          : country + L" / " + province);
                state->accepted = true;
                DestroyWindow(window);
                return 0;
            }
            if (LOWORD(wParam) == IdCancelZjx) {
                DestroyWindow(window);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            if (state->font) DeleteObject(state->font);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

bool ProfileDialogZjx::show(HINSTANCE instance, HWND parent, const UserZjx& current,
                            std::string& nickname, std::int64_t& birthTimestamp,
                            std::string& location) {
    const wchar_t* className = L"SocialPlatformProfileDialogZjx";
    ProfileDialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.current = current;
    state.dpi = app_internal::windowDpi(parent);
    const int width = scaled(state, 500);
    const int height = scaled(state, 320);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 L"修改个人信息", width, height, &state)) return false;
    if (!state.accepted) return false;
    nickname = state.nicknameValue;
    birthTimestamp = state.birthValue;
    location = state.locationValue;
    return true;
}
