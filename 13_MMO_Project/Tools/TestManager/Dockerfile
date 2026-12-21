# TestManager 웹(Docs/Plan/Common/003). 빌드 컨텍스트는 Tools/TestManager다.
# 결과 디렉터리는 실행할 때 /data/TestResults로 바인드 마운트한다(Infra/Monitoring/compose.yml).
FROM mcr.microsoft.com/dotnet/sdk:10.0 AS build
WORKDIR /src
# 프로젝트 파일만 먼저 복사해 restore를 나누면 Blazor 프레임워크 스크립트(_framework/blazor.web.js)가 게시본에서 빠져 한 번에 게시한다.
COPY TestManager.Core/ TestManager.Core/
COPY TestManager.Web/ TestManager.Web/
RUN dotnet publish TestManager.Web/TestManager.Web.csproj -c Release -o /app

# aspnet 이미지는 HTTP_PORTS=8080으로 듣는다.
FROM mcr.microsoft.com/dotnet/aspnet:10.0
WORKDIR /app
COPY --from=build /app .
ENV TESTMANAGER__RESULTSROOT=/data/TestResults
EXPOSE 8080
ENTRYPOINT ["dotnet", "TestManager.Web.dll"]
