#pragma once

static constexpr const char* DATES_HEADERS = R"ODATES(
#include <unicode/ucal.h>
)ODATES";

static constexpr const char* DATES_RUNTIME = R"ODATES(
using ODateCalendar = std::unique_ptr<UCalendar, decltype(&ucal_close)>;

inline void o_dates_check(UErrorCode status, const std::string& context) {
    if (U_FAILURE(status)) {
        throw std::runtime_error(context + ": " + u_errorName(status));
    }
}

inline ODateCalendar o_dates_calendar(const std::string& zone) {
    if (zone.empty() || zone.size() > 255) {
        throw std::runtime_error("Invalid time zone: " + zone);
    }
    std::vector<UChar> id;
    for (unsigned char c : zone) {
        if (c == 0 || c > 127) throw std::runtime_error("Invalid time zone: " + zone);
        id.push_back(static_cast<UChar>(c));
    }
    UErrorCode status = U_ZERO_ERROR;
    UBool systemId = false;
    UChar canonical[256];
    ucal_getCanonicalTimeZoneID(id.data(), static_cast<int32_t>(id.size()),
                                canonical, 256, &systemId, &status);
    if (U_FAILURE(status) || !systemId) {
        throw std::runtime_error("Unknown time zone: " + zone);
    }
    status = U_ZERO_ERROR;
    ODateCalendar calendar(ucal_open(id.data(), static_cast<int32_t>(id.size()),
                                     "en_US_POSIX", UCAL_GREGORIAN, &status),
                           ucal_close);
    o_dates_check(status, "Could not create calendar");
    if (!calendar) throw std::runtime_error("Could not create calendar");
    ucal_setGregorianChange(calendar.get(), -8640000000000000.0, &status);
    o_dates_check(status, "Could not configure calendar");
    ucal_setAttribute(calendar.get(), UCAL_REPEATED_WALL_TIME, UCAL_WALLTIME_FIRST);
    ucal_setAttribute(calendar.get(), UCAL_SKIPPED_WALL_TIME, UCAL_WALLTIME_NEXT_VALID);
    return calendar;
}

inline int o_dates_field(UCalendar* cal, UCalendarDateFields field) {
    UErrorCode status = U_ZERO_ERROR;
    int result = ucal_get(cal, field, &status);
    o_dates_check(status, "Could not read date");
    return result;
}

inline void o_dates_set_epoch(UCalendar* cal, long long epoch) {
    if (epoch < -62135596800LL || epoch > 253402300799LL) {
        throw std::runtime_error("Date is outside the supported years 1 through 9999");
    }
    UErrorCode status = U_ZERO_ERROR;
    ucal_setMillis(cal, static_cast<UDate>(epoch) * 1000.0, &status);
    o_dates_check(status, "Invalid timestamp");
    int era = o_dates_field(cal, UCAL_ERA);
    int year = o_dates_field(cal, UCAL_YEAR);
    if (era != 1 || year < 1 || year > 9999) {
        throw std::runtime_error("Date is outside the supported years 1 through 9999");
    }
}

inline long long o_dates_epoch(UCalendar* cal) {
    UErrorCode status = U_ZERO_ERROR;
    UDate millis = ucal_getMillis(cal, &status);
    o_dates_check(status, "Invalid date");
    if (millis < -62135596800000.0 || millis > 253402300799000.0) {
        throw std::runtime_error("Date is outside the supported years 1 through 9999");
    }
    long long epoch = static_cast<long long>(millis / 1000.0);
    o_dates_set_epoch(cal, epoch);
    return epoch;
}

inline bool o_dates_leap(long long year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

inline long long o_dates_parse(const std::string& text, const std::string& zone) {
    static const std::regex pattern(
        R"(^([0-9]{4})-([0-9]{2})-([0-9]{2})(?:[T ]([0-9]{2}):([0-9]{2}):([0-9]{2})(Z|[+-][0-9]{2}:[0-9]{2}(?::[0-9]{2})?)?)?$)");
    std::smatch match;
    if (!std::regex_match(text, match, pattern)) {
        throw std::runtime_error("Invalid ISO date: " + text);
    }
    int year = std::stoi(match[1]), month = std::stoi(match[2]), day = std::stoi(match[3]);
    int hour = match[4].matched ? std::stoi(match[4]) : 0;
    int minute = match[5].matched ? std::stoi(match[5]) : 0;
    int second = match[6].matched ? std::stoi(match[6]) : 0;
    static const int lengths[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (year < 1 || month < 1 || month > 12 || day < 1 ||
        day > lengths[month - 1] + (month == 2 && o_dates_leap(year) ? 1 : 0) ||
        hour > 23 || minute > 59 || second > 59) {
        throw std::runtime_error("Invalid ISO date: " + text);
    }
    auto target = o_dates_calendar(zone);
    std::string offset = match[7].matched ? match[7].str() : "";
    auto source = o_dates_calendar(offset.empty() ? zone : "UTC");
    ucal_clear(source.get());
    UErrorCode status = U_ZERO_ERROR;
    ucal_setDateTime(source.get(), year, month - 1, day, hour, minute, second, &status);
    o_dates_check(status, "Invalid date");
    long long epoch = o_dates_epoch(source.get());
    if (!offset.empty() && offset != "Z") {
        int hours = std::stoi(offset.substr(1, 2));
        int minutes = std::stoi(offset.substr(4, 2));
        int extraSeconds = offset.size() == 9 ? std::stoi(offset.substr(7, 2)) : 0;
        if (hours > 23 || minutes > 59 || extraSeconds > 59) {
            throw std::runtime_error("Invalid ISO offset: " + offset);
        }
        long long seconds = static_cast<long long>(hours * 60 + minutes) * 60 + extraSeconds;
        epoch += offset[0] == '+' ? -seconds : seconds;
    }
    o_dates_set_epoch(target.get(), epoch);
    return epoch;
}

inline long long o_dates_validate(long long epoch, const std::string& zone) {
    auto cal = o_dates_calendar(zone);
    o_dates_set_epoch(cal.get(), epoch);
    return epoch;
}

inline long long o_dates_now() {
    return static_cast<long long>(std::time(nullptr));
}

inline long long o_dates_component(long long epoch, const std::string& zone, const std::string& field) {
    auto cal = o_dates_calendar(zone);
    o_dates_set_epoch(cal.get(), epoch);
    if (field == "year") return o_dates_field(cal.get(), UCAL_YEAR);
    if (field == "month") return o_dates_field(cal.get(), UCAL_MONTH) + 1;
    if (field == "day") return o_dates_field(cal.get(), UCAL_DATE);
    if (field == "hour") return o_dates_field(cal.get(), UCAL_HOUR_OF_DAY);
    if (field == "minute") return o_dates_field(cal.get(), UCAL_MINUTE);
    if (field == "second") return o_dates_field(cal.get(), UCAL_SECOND);
    if (field == "weekday") return (o_dates_field(cal.get(), UCAL_DAY_OF_WEEK) + 5) % 7 + 1;
    if (field == "dayOfYear") return o_dates_field(cal.get(), UCAL_DAY_OF_YEAR);
    if (field == "daysInMonth") {
        UErrorCode status = U_ZERO_ERROR;
        int result = ucal_getLimit(cal.get(), UCAL_DATE, UCAL_ACTUAL_MAXIMUM, &status);
        o_dates_check(status, "Could not read date");
        return result;
    }
    throw std::runtime_error("Unknown date component: " + field);
}

inline long long o_dates_add(long long epoch, const std::string& zone,
                             long long amount, const std::string& unit) {
    auto cal = o_dates_calendar(zone);
    o_dates_set_epoch(cal.get(), epoch);
    if (amount == 0) return epoch;
    long long scale = unit == "seconds" ? 1 : unit == "minutes" ? 60 : unit == "hours" ? 3600 : 0;
    if (scale) {
        if (amount > 315537897599LL / scale || amount < -315537897599LL / scale) {
            throw std::runtime_error("Date arithmetic out of range");
        }
        return o_dates_validate(epoch + amount * scale, zone);
    }
    if (amount < std::numeric_limits<int32_t>::min() || amount > std::numeric_limits<int32_t>::max()) {
        throw std::runtime_error("Date arithmetic out of range");
    }
    UCalendarDateFields field;
    if (unit == "days") field = UCAL_DATE;
    else if (unit == "months") field = UCAL_MONTH;
    else if (unit == "years") field = UCAL_YEAR;
    else throw std::runtime_error("Unknown date unit: " + unit);
    UErrorCode status = U_ZERO_ERROR;
    ucal_add(cal.get(), field, static_cast<int32_t>(amount), &status);
    o_dates_check(status, "Date arithmetic failed");
    int year = o_dates_field(cal.get(), UCAL_YEAR);
    int month = o_dates_field(cal.get(), UCAL_MONTH);
    int day = o_dates_field(cal.get(), UCAL_DATE);
    int hour = o_dates_field(cal.get(), UCAL_HOUR_OF_DAY);
    int minute = o_dates_field(cal.get(), UCAL_MINUTE);
    int second = o_dates_field(cal.get(), UCAL_SECOND);
    if (o_dates_field(cal.get(), UCAL_ERA) != 1 || year < 1 || year > 9999) {
        throw std::runtime_error("Date is outside the supported years 1 through 9999");
    }
    ucal_clear(cal.get());
    ucal_setDateTime(cal.get(), year, month, day, hour, minute, second, &status);
    o_dates_check(status, "Date arithmetic failed");
    return o_dates_epoch(cal.get());
}

inline std::string o_dates_format(long long epoch, const std::string& zone, const std::string& pattern) {
    auto cal = o_dates_calendar(zone);
    o_dates_set_epoch(cal.get(), epoch);
    int y = o_dates_field(cal.get(), UCAL_YEAR);
    int m = o_dates_field(cal.get(), UCAL_MONTH) + 1;
    int d = o_dates_field(cal.get(), UCAL_DATE);
    int h = o_dates_field(cal.get(), UCAL_HOUR_OF_DAY);
    int min = o_dates_field(cal.get(), UCAL_MINUTE);
    int sec = o_dates_field(cal.get(), UCAL_SECOND);
    int weekday = o_dates_field(cal.get(), UCAL_DAY_OF_WEEK) - 1;
    int dayOfYear = o_dates_field(cal.get(), UCAL_DAY_OF_YEAR);
    int offset = (o_dates_field(cal.get(), UCAL_ZONE_OFFSET) + o_dates_field(cal.get(), UCAL_DST_OFFSET)) / 1000;
    static const char* shortDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* longDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char* shortMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    static const char* longMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    std::ostringstream result;
    auto number = [&](int value, int width) { result << std::setfill('0') << std::setw(width) << value; };
    for (size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] != '%') { result << pattern[i]; continue; }
        if (++i == pattern.size()) throw std::runtime_error("Incomplete date format");
        switch (pattern[i]) {
        case '%': result << '%'; break;
        case 'Y': number(y, 4); break;
        case 'm': number(m, 2); break;
        case 'd': number(d, 2); break;
        case 'H': number(h, 2); break;
        case 'M': number(min, 2); break;
        case 'S': number(sec, 2); break;
        case 'I': number(h % 12 == 0 ? 12 : h % 12, 2); break;
        case 'p': result << (h < 12 ? "AM" : "PM"); break;
        case 'a': result << shortDays[weekday]; break;
        case 'A': result << longDays[weekday]; break;
        case 'b': result << shortMonths[m - 1]; break;
        case 'B': result << longMonths[m - 1]; break;
        case 'j': number(dayOfYear, 3); break;
        case 'u': number((weekday + 6) % 7 + 1, 1); break;
        case 'F': number(y, 4); result << '-'; number(m, 2); result << '-'; number(d, 2); break;
        case 'T': number(h, 2); result << ':'; number(min, 2); result << ':'; number(sec, 2); break;
        case 'Z': result << zone; break;
        case 'z': {
            result << (offset < 0 ? '-' : '+');
            int absolute = offset < 0 ? -offset : offset;
            number(absolute / 3600, 2);
            result << ':';
            number((absolute % 3600) / 60, 2);
            if (absolute % 60) { result << ':'; number(absolute % 60, 2); }
            break;
        }
        default: throw std::runtime_error(std::string("Unknown date format token: %") + pattern[i]);
        }
    }
    return result.str();
}
)ODATES";
