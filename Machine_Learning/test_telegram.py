import json,urllib.request
from pathlib import Path
try:
 c=json.loads(Path(__file__).with_name('config.json').read_text(encoding='utf-8-sig'))
 r=urllib.request.Request('https://api.telegram.org/bot'+c['bot_token']+'/sendMessage',data=json.dumps({'chat_id':c['chat_id'],'text':'FireGuard manual notification test (not an emergency)'}).encode(),headers={'Content-Type':'application/json'})
 with urllib.request.urlopen(r,timeout=15) as f:print('Telegram test sent' if json.load(f).get('ok') else 'Telegram rejected test')
except Exception:print('Telegram test failed. Check token, recipient chat ID and network.');raise SystemExit(1)
