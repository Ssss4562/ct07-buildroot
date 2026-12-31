"""Adapt the pinned go-max-client endpoint without editing the module cache."""
import shutil
from pathlib import Path
import subprocess

module = 'github.com/MrCatchParkington/go-max-client/maxclient'
source = Path(subprocess.check_output(['go', 'list', '-f', '{{.Dir}}', module], text=True).strip()) / 'protocol.go'
old = 'wss://ws-api.oneme.ru/websocket'
new = 'wss://api.oneme.ru/websocket'
protocol = source.read_text()
if protocol.count(old) != 1 or protocol.count('AppVersion = "26.2.2"') != 1:
    raise SystemExit('Check MAX endpoint and protocol version before upgrading')
dest = Path('../work/ports').resolve()
dest.mkdir(parents=True, exist_ok=True)
local = dest / 'max-module'
local.mkdir(exist_ok=True)
(local / 'maxclient').mkdir(exist_ok=True)
for f in source.parent.glob("*.go"):
    if not f.name.endswith('_test.go'):
        shutil.copyfile(f, local / 'maxclient' / f.name)
for name in ('go.mod', 'LICENSE'):
    shutil.copyfile(source.parent.parent / name, local / name)
(local / 'maxclient/protocol.go').write_text(protocol.replace(old, new).replace('AppVersion = "26.2.2"', 'AppVersion = "26.12.10"'))
mod = dest / 'clients.mod'
mod.write_text(Path('go.mod').read_text() + '\nreplace github.com/MrCatchParkington/go-max-client => "' + str(local) + '"\n')
shutil.copyfile('go.sum', dest / 'clients.sum')
def replace(name, before, after):
    path = local / 'maxclient' / name
    text = path.read_text()
    if text.count(before) != 1:
        raise SystemExit("Recheck MAX transport patch in " + name)
    path.write_text(text.replace(before,after))

replace('protocol.go', 'json.Marshal(req)', 'encodeV10(req.Seq,req.Opcode,req.Payload)')
replace('client.go','websocket.MessageText, data','websocket.MessageBinary, data')
replace('client.go','json.Unmarshal(data, &pkt)','decodeV10(data, &pkt)')
shutil.copyfile('transport.go.in', local/'maxclient/transport.go')
# Keep the initial list so the UI doesn't send a duplicate login.
replace('client.go','type Client struct {','type Client struct {\n\tloginResult []byte')
replace('auth.go','var lbtPayload map[string]json.RawMessage','c.loginResult=lbtResp.Payload\n\tvar lbtPayload map[string]json.RawMessage')
replace('auth.go','c.log.Info("authenticated by token")','c.loginResult=resp.Payload\n\tc.log.Info("authenticated by token")')
