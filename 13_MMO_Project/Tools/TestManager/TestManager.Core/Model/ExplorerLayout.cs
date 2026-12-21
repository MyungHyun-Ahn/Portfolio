namespace TestManager.Core.Model;

// 화면 왼쪽 탐색기의 폴더 구성(TestResults/explorer.json). 시나리오 디렉터리는 옮기지 않고 어느 폴더에 보일지만 기록한다.
// 폴더는 중첩된다. 기록이 없는 시나리오(새로 수집된 것 등)는 맨 위 단계에 보인다.
public sealed class ExplorerLayout
{
    public int SchemaVersion { get; set; } = RunDocument.CurrentSchemaVersion;
    public List<ExplorerFolder> Folders { get; set; } = [];
    // 시나리오 ID → 폴더 ID.
    public SortedDictionary<string, string> ScenarioFolders { get; set; } = new(StringComparer.Ordinal);

    public ExplorerFolder? Find(string folderId) => Folders.FirstOrDefault(folder => folder.Id == folderId);

    public ExplorerFolder AddFolder(string name, string? parentId)
    {
        var folder = new ExplorerFolder { Id = Guid.NewGuid().ToString("N")[..8], Name = name, ParentId = parentId };
        Folders.Add(folder);
        return folder;
    }

    // 폴더를 지우면 안에 있던 폴더와 시나리오는 한 단계 위로 올라간다. 시나리오 데이터는 지우지 않는다.
    public void RemoveFolder(string folderId)
    {
        ExplorerFolder folder = Find(folderId) ?? throw new KeyNotFoundException(folderId);
        foreach (ExplorerFolder child in Folders.Where(child => child.ParentId == folderId))
        {
            child.ParentId = folder.ParentId;
        }

        foreach (string scenarioId in ScenarioFolders.Where(pair => pair.Value == folderId).Select(pair => pair.Key).ToList())
        {
            MoveScenario(scenarioId, folder.ParentId);
        }

        Folders.Remove(folder);
    }

    // folderId가 null이면 맨 위 단계로 옮긴다.
    public void MoveScenario(string scenarioId, string? folderId)
    {
        if (folderId is null)
        {
            ScenarioFolders.Remove(scenarioId);
        }
        else
        {
            ScenarioFolders[scenarioId] = folderId;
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

    public string? FolderOf(string scenarioId) => ScenarioFolders.GetValueOrDefault(scenarioId);
}

public sealed class ExplorerFolder
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string? ParentId { get; set; }
}
