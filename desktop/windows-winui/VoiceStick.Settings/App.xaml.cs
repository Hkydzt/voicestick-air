using Microsoft.UI.Xaml;

namespace VoiceStick.Settings;

public partial class App : Application
{
    public static Window? MainAppWindow { get; private set; }
    private static readonly string LogPath = Path.Combine(Path.GetTempPath(), "voicestick-settings-winui.log");

    public App()
    {
        InitializeComponent();
        UnhandledException += (_, args) =>
        {
            File.AppendAllText(LogPath, DateTime.Now.ToString("s") + " UNHANDLED: " + args.Exception + "\n");
        };
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        try
        {
            File.AppendAllText(LogPath, DateTime.Now.ToString("s") + " OnLaunched start\n");
            var w = new MainWindow();
            MainAppWindow = w;
            w.Closed += (_, _) => File.AppendAllText(LogPath, DateTime.Now.ToString("s") + " MainWindow closed\n");
            w.Activate();
            File.AppendAllText(LogPath, DateTime.Now.ToString("s") + " OnLaunched end\n");
        }
        catch (Exception ex)
        {
            File.AppendAllText(LogPath, DateTime.Now.ToString("s") + " OnLaunched EX: " + ex + "\n");
            throw;
        }
    }
}
