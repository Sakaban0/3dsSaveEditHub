"""Install the two packaging utilities under a local build directory (Linux x86_64)."""
import hashlib, io, json, pathlib, urllib.request, zipfile
out = pathlib.Path("build-tools")
out.mkdir(exist_ok=True)
def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent":"SaveEditHub-build"})
    with urllib.request.urlopen(req, timeout=90) as stream:
        return stream.read()
def install(repo,tag,archive,filename,expected=None):
    release = json.loads(fetch(f"https://api.github.com/repos/{repo}/releases/tags/{tag}"))
    info = next(x for x in release["assets"] if x["name"]==archive)
    digest = expected or (info.get("digest") or "").removeprefix("sha256:")
    if len(digest)!=64:
        raise ValueError("Missing release digest for "+archive)
    content = fetch(info["browser_download_url"])
    if hashlib.sha256(content).hexdigest()!=digest:
        raise ValueError("Unexpected release digest for "+archive)
    with zipfile.ZipFile(io.BytesIO(content)) as z:
        matches=[x for x in z.namelist() if x==filename or x.endswith("/"+filename)]
        if len(matches)!=1:raise ValueError("Unexpected archive layout: "+archive)
        path = out / pathlib.Path(filename).name
        path.write_bytes(z.read(matches[0]))
        path.chmod(0o755)
install("3DSGuy/Project_CTR","makerom-v0.19.0","makerom-v0.19.0-ubuntu_x86_64.zip","makerom")
install("Epicpkmn11/bannertool","v1.2.2","bannertool.zip","linux-x86_64/bannertool",
        "e4259c08fe8944ebadd5f4b96f9a8603e5427338074cfc46323fbbc3410d51ed")
