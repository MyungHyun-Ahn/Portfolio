using System.Text.Json.Serialization;

namespace TestManager.Core.Model;

// 화면 왼쪽 탐색기의 폴더 구성. 항목 자체는 옮기지 않고 어느 폴더에 보일지만 기록한다. 폴더는 중첩된다.
// 부하 테스트의 항목은 시나리오(TestResults/explorer.json)이고, 회귀 테스트의 항목은 시험(Tests/tests.json)이다.
// 기록이 없는 항목(새로 생긴 것 등)은 맨 위 단계에 보인다.
public sealed class ExplorerLayout
{
    public int SchemaVersion { get; set; } = RunDocument.CurrentSchemaVersion;
    public List<ExplorerFolder> Folders { get; set; } = [];
    // 항목 ID → 폴더 ID. explorer.json에 이미 쓰고 있는 이름으로 저장한다.
    [JsonPropertyName("scenarioFolders")]
    public SortedDictionary<string, string> ItemFolders { get; set; } = new(StringComparer.Ordinal);

    public ExplorerFolder? Find(string folderId) => Folders.FirstOrDefault(folder => folder.Id == folderId);

    public ExplorerFolder AddFolder(string name, string? parentId)
    {
        var folder = new ExplorerFolder { Id = Guid.NewGuid().ToString("N")[..8], Name = name, ParentId = parentId };
        Folders.Add(folder);
        return folder;
    }

    // 폴더를 지우면 안에 있던 폴더와 항목은 한 단계 위로 올라간다. 항목은 지우지 않는다.
    public void RemoveFolder(string folderId)
    {
        ExplorerFolder folder = Find(folderId) ?? throw new KeyNotFoundException(folderId);
        foreach (ExplorerFolder child in Folders.Where(child => child.ParentId == folderId))
        {
            child.ParentId = folder.ParentId;
        }

        foreach (string itemId in ItemFolders.Where(pair => pair.Value == folderId).Select(pair => pair.Key).ToList())
        {
            MoveItem(itemId, folder.ParentId);
        }

        Folders.Remove(folder);
    }

    // folderId가 null이면 맨 위 단계로 옮긴다.
    public void MoveItem(string itemId, string? folderId)
    {
        if (folderId is null)
        {
            ItemFolders.Remove(itemId);
        }
        else
        {
            ItemFolders[itemId] = folderId;
        }
    }

    // 자기 자신이나 하위 폴더 안으로는 옮기지 않는다(옮기면 순환이 생긴다).
    public bool CanMoveFolder(string folderId, string? parentId)
    {
        for (string? current = parentId; current is not null; current = Find(current)?.ParentId)
        {
            if (current == folderId)
            {
                return false;
            }
        }

        return true;
    }

    public string? FolderOf(string itemId) => ItemFolders.GetValueOrDefault(itemId);
}

public sealed class ExplorerFolder
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string? ParentId { get; set; }
}
