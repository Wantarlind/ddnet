#ifndef GAME_CLIENT_COMPONENTS_STATA_H
#define GAME_CLIENT_COMPONENTS_STATA_H

#include <engine/console.h>

#include <game/client/component.h>

#include <memory>

class IHttpRequest;

// Console command `stata`: date and time, ASCII drawings and the weather in Chisinau.
// Data comes from open-meteo.com (no API key needed).
class CStata : public CComponent
{
	std::shared_ptr<IHttpRequest> m_pNow;
	std::shared_ptr<IHttpRequest> m_pDays;

	// captured at the moment the command was entered
	char m_aDate[32] = "";
	char m_aTime[16] = "";
	int m_Month = 1;
	int m_WeekDay = 0;

	static void ConStata(IConsole::IResult *pResult, void *pUserData);

	void Start();
	void PrintReport();
	void Print(const char *pLine);
	void PrintArt(const char *const *ppWeather);
	std::shared_ptr<IHttpRequest> Request(const char *pUrl);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnRender() override;
};

#endif
