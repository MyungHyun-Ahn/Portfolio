using TestManager.Core.Model;

namespace TestManager.Core.Sources;

// 배포본 version.txt(key=value 줄)를 읽는다. Upload_GameServer·Copy_GameDummy가 쓰는 형식이다.
public static class VersionFile
{
    public static BuildVersion Parse(string text)
    {
        var values = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (string line in text.Split('\n'))
        {
            int separator = line.IndexOf('=');
            if (separator > 0)
            {
                values[line[..separator].Trim()] = line[(separator + 1)..].Trim();
            }
        }

        if (!values.TryGetValue("commit", out string? commit) || commit.Length != 40)
        {
            throw new InvalidDataException("version.txt has no 40-character commit.");
        }

        return new BuildVersion
        {
            Commit = commit,
            IsDirty = values.GetValueOrDefault("dirty") == "true",
            Release = values.GetValueOrDefault("release", ""),
            Subject = values.GetValueOrDefault("subject", ""),
        };
    }
}
