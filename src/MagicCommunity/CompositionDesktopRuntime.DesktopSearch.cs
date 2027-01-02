using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
namespace MagicCommunity;

public sealed partial class CompositionDesktopRuntime
{
    [DllImport("shlwapi.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern int AssocQueryStringW(uint flags, uint kind, string protocol, string verb,
        [Out] StringBuilder output, ref uint length);

    internal static ProcessStartInfo BrowserSearch(string query)
    {
        // Resolve the current user's HTTPS association on every submission, including after a default change.
        const uint isProtocol = 0x1000, executable = 2;
        var path = new StringBuilder(32768);
        uint length = (uint)path.Capacity;
        if (AssocQueryStringW(isProtocol, executable, "https", "open", path, ref length) != 0 ||
            !Path.IsPathFullyQualified(path.ToString()) || !File.Exists(path.ToString()))
            throw new InvalidOperationException("未找到可用的默认浏览器，请检查 Windows 默认应用设置。");

        // Windows browser search syntax. A single argument keeps URLs and leading switches as search text.
        var target = new ProcessStartInfo(path.ToString()) { UseShellExecute = false };
        target.ArgumentList.Add("? " + query);
        return target;
    }

    private async Task<object> DesktopStartSearch(JsonElement request)
    {
        if (disposed || !connected || preview || independentSystem is null)
            throw new InvalidOperationException("开始搜索服务尚未就绪。");
        var intent = await ui.InvokeAsync(() =>
        {
            string boardId = Text(request, "board");
            var board = Board(boardId);
            var card = DesktopCards.Require(board, Text(request, "cardId"));
            if (!(bridge?.NativeCardDefinitions ?? catalog.Types).Any(definition => definition.Type == card.Type &&
                definition.Sizes.Any(size => size.Columns == card.Columns && size.Rows == card.Rows)))
                throw new InvalidOperationException("搜索卡片类型尚未安装或尺寸已变化。");
            bool placed = board.Grid?.Placements.ContainsKey(DesktopCards.Key(card)) == true;
            return NativeDesktopStartSearch.Read(request, card.Type, card.Columns, card.Rows,
                visible.Contains(boardId), placed, preview);
        });
        if (!request.TryGetProperty("phase", out var phase))
            return await independentSystem.OpenDesktopStartSearch(intent.Query,
                JsonSerializer.SerializeToElement(new { x = intent.X, y = intent.Y }));
        if (phase.GetString() == "web")
        {
            try
            {
                await Task.Run(() => Process.Start(BrowserSearch(intent.Query))?.Dispose(), stop.Token);
            }
            catch (System.ComponentModel.Win32Exception)
            {
                throw new InvalidOperationException("无法打开网页搜索，请检查 Windows 默认浏览器设置。");
            }
            return new { opened = true };
        }
        return await independentSystem.CardResults(intent.Query, Text(request,"board"), Text(request,"cardId"),
            phase.GetString(), request.TryGetProperty("ticket", out var ticket) ? ticket.GetString() : null,
            request.TryGetProperty("choice", out var choice) ? choice.GetInt32() : -1);
    }
}
