# Plays the menu bar app: starts the helper, prints what it reports, and answers its questions.
#   python3 app.py FOLDER yes|no [wait10] ["play some music"] ['{"do":"stop"}'] ...     yes: every question is allowed. SLOW=5: only after 5 seconds
import subprocess, json, sys, threading, time, os
H=os.path.dirname(os.path.abspath(__file__)); D=os.path.abspath(sys.argv[1]); os.makedirs(D,exist_ok=True); env=dict(ROWLET_CLAUDE=H+'/fake-claude.mjs',ROWLET_APP=H+'/fake-speaker',ROWLET_OSASCRIPT=H+'/fake-osascript',ROWLET_OPEN=H+'/fake-open',ROWLET_HOST='127.0.0.1:8080')|dict(os.environ,ROWLET_DATA=D,ROWLET_LOG=D+'/session.log',FAKE_LOG=D+'/fake.log')
p=subprocess.Popen(['node',H+'/../helper/helper.mjs'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,env=env); allow=(sys.argv[2] if len(sys.argv)>2 else 'yes')=='yes'; t0=time.time()
def send(o): p.stdin.write(json.dumps(o)+'\n'); p.stdin.flush()
def rd():
    for l in p.stdout:
        print(f'{time.time()-t0:5.1f} app <- {l.strip()}',flush=True); m=json.loads(l)
        if 'ask' in m: time.sleep(float(os.environ.get("SLOW",".3"))); send({'do':'answer','id':m['ask']['id'],'allow':allow})
threading.Thread(target=rd,daemon=True).start()
for s in sys.argv[3:]:
    if s.startswith('wait'): time.sleep(float(s[4:]))
    else: send(json.loads(s) if s[0]=='{' else {'do':'task','text':s})
send({'do':'quit'}); print('helper ended with',p.wait(8))
