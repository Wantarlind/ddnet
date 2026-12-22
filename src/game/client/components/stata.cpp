#include "stata.h"

#include <base/str.h>
#include <base/time.h>

#include <engine/http.h>
#include <engine/shared/json.h>

#include <game/client/gameclient.h>

#include <cmath>

namespace
{
// Each URL must stay below 256 characters (size of the request's URL buffer), so there are two of them.
const char *const URL_NOW =
	"https://api.open-meteo.com/v1/forecast?latitude=47.01&longitude=28.86&timezone=auto&wind_speed_unit=ms"
	"&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,surface_pressure,wind_speed_10m,wind_direction_10m,is_day";
const char *const URL_DAYS =
	"https://api.open-meteo.com/v1/forecast?latitude=47.01&longitude=28.86&timezone=auto&wind_speed_unit=ms&past_days=7&forecast_days=3"
	"&daily=temperature_2m_max,temperature_2m_min,precipitation_sum,precipitation_probability_max,sunrise,sunset";

constexpr int PAST_DAYS = 7; // index of "today" in the daily arrays
constexpr int ART_LINES = 6;
typedef const char *TArt[ART_LINES];

// weather drawings
const TArt ART_SUN = {
	"    \\  |  /",
	"     .---.",
	" -- (     ) --",
	"     `---'",
	"    /  |  \\",
	""};
const TArt ART_MOON = {
	"       _..    *",
	"  *  .' .-`",
	"    /  /",
	"    |  |      *",
	"    \\  '.___",
	"  *  '.__..'"};
const TArt ART_PARTLY = {
	"   \\  /",
	" _ /\"\".-.",
	"   \\_(   ).",
	"   /(___(__)",
	"",
	""};
const TArt ART_CLOUD = {
	"",
	"      .--.",
	"   .-(    ).",
	"  (___.__)__)",
	"",
	""};
const TArt ART_FOG = {
	"",
	" _ - _ - _ -",
	"  _ - _ - _",
	" _ - _ - _ -",
	"  _ - _ - _",
	""};
const TArt ART_RAIN = {
	"      .--.",
	"   .-(    ).",
	"  (___.__)__)",
	"   ' ' ' ' '",
	"  ' ' ' ' '",
	""};
const TArt ART_SNOW = {
	"      .--.",
	"   .-(    ).",
	"  (___.__)__)",
	"   *  *  *  *",
	"     *  *  *",
	""};
const TArt ART_THUNDER = {
	"      .--.",
	"   .-(    ).",
	"  (___.__)__)",
	"   ' /_ ' /_",
	"    ' /  ' /",
	""};

// season drawings
const TArt SEASON_SPRING = {
	"   (\\ /)",
	"   ( . .)",
	"   c(\")(\")",
	" ,,,@,,,@,,,",
	"",
	""};
const TArt SEASON_SUMMER = {
	"    \\  |  /",
	"     .---.",
	" -- ( ^_^ ) --",
	"     `---'",
	"    /  |  \\",
	" ~~~~~~~~~~~~~"};
const TArt SEASON_AUTUMN = {
	"      .---.",
	"   .-(     ).",
	"  (___.___)__)",
	"   / / / / /",
	"  / / / / /",
	" ~ , ~ , ~ , ~"};
const TArt SEASON_WINTER = {
	"     *       .--.",
	"    /_\\   .-(    ).",
	"   /_o_\\ (___.__)__)",
	"  /_o_o_\\  *  *  *",
	" /o_o_o_o\\   *  *",
	"    |_|  *  *  *"};

const TArt &WeatherArt(int Code, bool IsDay)
{
	if(Code <= 1)
		return IsDay ? ART_SUN : ART_MOON;
	if(Code == 2)
		return ART_PARTLY;
	if(Code == 45 || Code == 48)
		return ART_FOG;
	if(Code >= 95)
		return ART_THUNDER;
	if((Code >= 71 && Code <= 77) || Code == 85 || Code == 86)
		return ART_SNOW;
	if(Code >= 51)
		return ART_RAIN;
	return ART_CLOUD;
}

const char *WeatherName(int Code)
{
	if(Code == 0)
		return "ясно";
	if(Code == 1)
		return "преимущественно ясно";
	if(Code == 2)
		return "переменная облачность";
	if(Code == 3)
		return "пасмурно";
	if(Code == 45 || Code == 48)
		return "туман";
	if(Code >= 95)
		return "гроза";
	if((Code >= 71 && Code <= 77) || Code == 85 || Code == 86)
		return "снег";
	if(Code == 56 || Code == 57 || Code == 66 || Code == 67)
		return "ледяной дождь";
	if(Code >= 80)
		return "ливень";
	if(Code >= 61)
		return "дождь";
	if(Code >= 51)
		return "морось";
	return "облачно";
}

const char *WindName(double Degrees)
{
	static const char *const s_apNames[] = {"С", "СВ", "В", "ЮВ", "Ю", "ЮЗ", "З", "СЗ"};
	return s_apNames[((int)std::lround(Degrees / 45.0) % 8 + 8) % 8];
}

bool Number(const json_value *pValue, double &Out)
{
	if(!pValue)
		return false;
	if(pValue->type == json_integer)
		Out = (double)pValue->u.integer;
	else if(pValue->type == json_double)
		Out = pValue->u.dbl;
	else
		return false;
	return true;
}

bool Field(const json_value *pObject, const char *pName, double &Out)
{
	return Number(json_object_get(pObject, pName), Out);
}

bool Day(const json_value *pDaily, const char *pName, int Index, double &Out)
{
	return Number(json_array_get(json_object_get(pDaily, pName), Index), Out);
}

// "2026-12-22T07:49" -> "07:49"
const char *DayClock(const json_value *pDaily, const char *pName, int Index)
{
	const json_value *pValue = json_array_get(json_object_get(pDaily, pName), Index);
	if(!pValue || pValue->type != json_string)
		return "--:--";
	const char *pText = json_string_get(pValue);
	return str_length(pText) >= 16 ? pText + 11 : "--:--";
}

const json_value *Section(const json_value *pRoot, const char *pName)
{
	if(!pRoot || pRoot->type != json_object)
		return nullptr;
	const json_value *pSection = json_object_get(pRoot, pName);
	return pSection && pSection->type == json_object ? pSection : nullptr;
}
} // namespace

void CStata::OnConsoleInit()
{
	Console()->Register("stata", "", CFGFLAG_CLIENT, ConStata, this, "Show date, time and the weather in Chisinau with ASCII drawings");
}

void CStata::ConStata(IConsole::IResult *pResult, void *pUserData)
{
	((CStata *)pUserData)->Start();
}

std::shared_ptr<IHttpRequest> CStata::Request(const char *pUrl)
{
	std::shared_ptr<IHttpRequest> pRequest = HttpGet(pUrl);
	pRequest->Timeout(CTimeout{4000, 10000, 500, 5});
	pRequest->MaxResponseSize(64 * 1024);
	pRequest->LogProgress(HTTPLOG::NONE);
	Http()->Run(pRequest);
	return pRequest;
}

void CStata::Start()
{
	if(m_pNow)
	{
		Print("stata: погода ещё загружается...");
		return;
	}

	char aBuf[8];
	str_timestamp_format(m_aDate, sizeof(m_aDate), "%d.%m.%Y");
	str_timestamp_format(m_aTime, sizeof(m_aTime), "%H:%M:%S");
	str_timestamp_format(aBuf, sizeof(aBuf), "%m");
	m_Month = str_toint(aBuf);
	str_timestamp_format(aBuf, sizeof(aBuf), "%w");
	m_WeekDay = str_toint(aBuf);

	Print("stata: загружаю погоду в Кишинёве...");
	m_pNow = Request(URL_NOW);
	m_pDays = Request(URL_DAYS);
}

void CStata::OnRender()
{
	if(!m_pNow || !m_pNow->Done() || !m_pDays->Done())
		return;
	PrintReport();
	m_pNow = nullptr;
	m_pDays = nullptr;
}

void CStata::Print(const char *pLine)
{
	GameClient()->m_GameConsole.PrintLine(CGameConsole::CONSOLETYPE_LOCAL, pLine);
}

// weather on the left (if there is any), the season on the right
void CStata::PrintArt(const char *const *ppWeather)
{
	const TArt &Season = m_Month >= 3 && m_Month <= 5 ? SEASON_SPRING :
			     m_Month >= 6 && m_Month <= 8 ? SEASON_SUMMER :
			     m_Month >= 9 && m_Month <= 11 ? SEASON_AUTUMN :
							      SEASON_WINTER;
	for(int i = 0; i < ART_LINES; ++i)
	{
		char aLine[128];
		if(ppWeather)
			str_format(aLine, sizeof(aLine), "  %-22s%s", ppWeather[i], Season[i]);
		else
			str_format(aLine, sizeof(aLine), "  %s", Season[i]);
		GameClient()->m_GameConsole.PrintArtLine(aLine);
	}
}

void CStata::PrintReport()
{
	json_value *pNowJson = m_pNow->State() == EHttpState::DONE ? m_pNow->ResultJson() : nullptr;
	json_value *pDaysJson = m_pDays->State() == EHttpState::DONE ? m_pDays->ResultJson() : nullptr;
	const json_value *pNow = Section(pNowJson, "current");
	const json_value *pDaily = Section(pDaysJson, "daily");

	static const char *const s_apWeekDays[] = {"воскресенье", "понедельник", "вторник", "среда", "четверг", "пятница", "суббота"};
	const char *pSeason = m_Month >= 3 && m_Month <= 5 ? "весна" :
			      m_Month >= 6 && m_Month <= 8 ? "лето" :
			      m_Month >= 9 && m_Month <= 11 ? "осень" :
							       "зима";

	char aBuf[256];
	Print("========== STATA: Кишинёв ==========");
	str_format(aBuf, sizeof(aBuf), "Дата: %s (%s), время: %s, сезон: %s", m_aDate, s_apWeekDays[m_WeekDay % 7], m_aTime, pSeason);
	Print(aBuf);

	double Temp, Feels, Humidity, Code, Pressure, Wind, WindDir, IsDay;
	const bool HasNow = pNow &&
			    Field(pNow, "temperature_2m", Temp) && Field(pNow, "apparent_temperature", Feels) &&
			    Field(pNow, "relative_humidity_2m", Humidity) && Field(pNow, "weather_code", Code) &&
			    Field(pNow, "surface_pressure", Pressure) && Field(pNow, "wind_speed_10m", Wind) &&
			    Field(pNow, "wind_direction_10m", WindDir) && Field(pNow, "is_day", IsDay);

	PrintArt(HasNow ? WeatherArt((int)Code, IsDay != 0.0) : nullptr);

	if(HasNow)
	{
		str_format(aBuf, sizeof(aBuf), "Сейчас: %s, %.1f °C (ощущается как %.1f °C)", WeatherName((int)Code), Temp, Feels);
		Print(aBuf);
		str_format(aBuf, sizeof(aBuf), "Влажность: %.0f%%, давление: %.0f мм рт. ст., ветер: %.1f м/с (%s)", Humidity, Pressure * 0.750062, Wind, WindName(WindDir));
		Print(aBuf);
	}
	else
		Print("Не удалось получить текущую погоду, проверь интернет и попробуй ещё раз.");

	if(pDaily)
	{
		static const char *const s_apDays[] = {"Сегодня", "Завтра", "Послезавтра"};
		for(int i = 0; i < 3; ++i)
		{
			double Max, Min, Rain, Chance;
			const int Index = PAST_DAYS + i;
			if(!Day(pDaily, "temperature_2m_max", Index, Max) || !Day(pDaily, "temperature_2m_min", Index, Min) ||
				!Day(pDaily, "precipitation_sum", Index, Rain))
				continue;
			char aChance[32] = "";
			if(Day(pDaily, "precipitation_probability_max", Index, Chance))
				str_format(aChance, sizeof(aChance), " (вероятность %.0f%%)", Chance);
			str_format(aBuf, sizeof(aBuf), "%s: от %.1f до %.1f °C, осадки %.1f мм%s", s_apDays[i], Min, Max, Rain, aChance);
			Print(aBuf);
		}
		str_format(aBuf, sizeof(aBuf), "Восход: %s, закат: %s", DayClock(pDaily, "sunrise", PAST_DAYS), DayClock(pDaily, "sunset", PAST_DAYS));
		Print(aBuf);

		// statistics over the previous week
		double SumMax = 0.0, SumMin = 0.0, SumRain = 0.0, Warmest = 0.0, Coldest = 0.0;
		int Count = 0, RainDays = 0;
		for(int i = 0; i < PAST_DAYS; ++i)
		{
			double Max, Min, Rain;
			if(!Day(pDaily, "temperature_2m_max", i, Max) || !Day(pDaily, "temperature_2m_min", i, Min) ||
				!Day(pDaily, "precipitation_sum", i, Rain))
				continue;
			Warmest = Count == 0 || Max > Warmest ? Max : Warmest;
			Coldest = Count == 0 || Min < Coldest ? Min : Coldest;
			SumMax += Max;
			SumMin += Min;
			SumRain += Rain;
			RainDays += Rain >= 0.1 ? 1 : 0;
			++Count;
		}
		if(Count > 0)
		{
			str_format(aBuf, sizeof(aBuf), "За прошлые %d дн.: в среднем днём %.1f °C, ночью %.1f °C", Count, SumMax / Count, SumMin / Count);
			Print(aBuf);
			str_format(aBuf, sizeof(aBuf), "Максимум %.1f °C, минимум %.1f °C, осадки %.1f мм, дней с осадками: %d", Warmest, Coldest, SumRain, RainDays);
			Print(aBuf);
		}
	}
	else
		Print("Не удалось получить прогноз и статистику.");

	Print("Данные: open-meteo.com");

	if(pNowJson)
		json_value_free(pNowJson);
	if(pDaysJson)
		json_value_free(pDaysJson);
}
