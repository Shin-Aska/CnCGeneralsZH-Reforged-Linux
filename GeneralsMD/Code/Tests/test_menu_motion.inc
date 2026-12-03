// Player launch flags retain authored menu timing; automation can still explicitly skip it.
#include "GameClient/Shell.h"
#include "GameClient/WindowLayout.h"

TEST(player_launch_flags_keep_animations_and_explicit_skip_flags_still_disable_them)
{
	GlobalData *saved = TheWritableGlobalData;
	TheWritableGlobalData = NEW GlobalData;
	char exe[] = "generals";
	char noSizzle[] = "-nosizzle";
	char noShellMap[] = "-noshellmap";
	char *playerArgs[] = { exe, noSizzle, noShellMap };
	parseCommandLine( 3, playerArgs );
	CHECK( TheGlobalData->m_animateWindows );
	CHECK( !TheGlobalData->m_playSizzle );
	CHECK( !TheGlobalData->m_shellMapOn );
	CHECK_EQ( TheGlobalData->m_menuTransitionSpeed, 100 );

	char noAnimation[] = "-noShellAnim";
	char *skipArgs[] = { exe, noAnimation };
	parseCommandLine( 2, skipArgs );
	CHECK( !TheGlobalData->m_animateWindows );

	TheWritableGlobalData->m_animateWindows = TRUE;
	char quickStart[] = "-quickstart";
	char *quickArgs[] = { exe, quickStart };
	parseCommandLine( 2, quickArgs );
	CHECK( !TheGlobalData->m_animateWindows );
	delete TheWritableGlobalData;
	TheWritableGlobalData = saved;
}

// The shutdown callback deliberately stays pending, as a real outgoing animation does.
static Int timedMenuShutdownCalls;
static void timedMenuShutdown( WindowLayout *, void * ) { ++timedMenuShutdownCalls; }

class TimedMenuShell : public Shell
{
public:
	void attach( WindowLayout *layout ) { linkScreen( layout ); }
	void detach( WindowLayout *layout ) { unlinkScreen( layout ); m_pendingPush = m_pendingPop = FALSE; }
	Bool pushing() const { return m_pendingPush; }
	Bool popping() const { return m_pendingPop; }
};

TEST(timed_menu_shutdown_runs_once_despite_repeated_or_conflicting_navigation)
{
	// A filtered test run has not bootstrapped the engine pools through another test.
	if( !bootOnce() )
	{
		CHECK( FALSE );
		return;
	}
	// Reuse the fixed 800x600 concrete display supplied by test_cinematic_camera.inc.
	// Spiral animation construction reads TheDisplay before any windows are registered.
	CinematicCameraDisplay display;
	Display *savedDisplay = TheDisplay;
	TheDisplay = &display;
	{
		TimedMenuShell shell;
		// Use the same pool allocator as GameWindowManager::winCreateLayout.
		WindowLayout *layout = newInstance(WindowLayout);
		layout->setShutdown( timedMenuShutdown );
		shell.attach( layout );
		timedMenuShutdownCalls = 0;
		shell.pop();
		shell.pop();
		shell.push( AsciiString("Menus/OptionsMenu.wnd") );
		CHECK_EQ( timedMenuShutdownCalls, 1 );
		CHECK( shell.popping() );
		CHECK( !shell.pushing() );
		shell.detach( layout );

		shell.attach( layout );
		timedMenuShutdownCalls = 0;
		shell.push( AsciiString("Menus/OptionsMenu.wnd") );
		shell.push( AsciiString("Menus/CreditsMenu.wnd") );
		shell.pop();
		CHECK_EQ( timedMenuShutdownCalls, 1 );
		CHECK( shell.pushing() );
		CHECK( !shell.popping() );
		shell.detach( layout );
		layout->deleteInstance();
	} // Destroy Shell and all animation processors while the display is still available.
	TheDisplay = savedDisplay;
}
