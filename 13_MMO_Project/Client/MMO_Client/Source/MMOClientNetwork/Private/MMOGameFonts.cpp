#include "MMOGameFonts.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"

FSlateFontInfo MMOGameFonts::Damage(int32 Size)
{
	static const auto Face = MakeShared<FStandaloneCompositeFont>(NAME_None,
		FPaths::ProjectContentDir() / TEXT("Fonts/K_Damage.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	return FSlateFontInfo(Face, Size);
}

FSlateFontInfo MMOGameFonts::UI(int32 Size)
{
	static const auto Face = MakeShared<FStandaloneCompositeFont>(NAME_None,
		FPaths::ProjectContentDir() / TEXT("Fonts/NanumGothicBold.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	return FSlateFontInfo(Face, Size);
}
