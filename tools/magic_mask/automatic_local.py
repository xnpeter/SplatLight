"""Local-only automatic Metal analysis bootstrap. No asset leaves this computer.

uv supplies an isolated Python. First use installs pinned dependencies and the
official SAM 2.1 Small checkpoint under Application Support; later jobs reuse it.
"""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import sys

SAM_COMMIT='2b90b9f5ceec907a1c18123530e92e794ad901a4'
MODEL_URL='https://dl.fbaipublicfiles.com/segment_anything_2/092824/sam2.1_hiera_small.pt'
MODEL_SHA='6d1aa6f30de5c92224f8172114de081d104bbd23dd9dc5c58996f0cad5dc4d38'


def emit(message):print(json.dumps({'message':message},ensure_ascii=False),flush=True)
def digest(path):
    h=hashlib.sha256()
    with open(path,'rb') as f:
        for block in iter(lambda:f.read(4*1024*1024),b''):h.update(block)
    return h.hexdigest()


def run_child(args,env):
    child=subprocess.Popen(args,env=env,start_new_session=True)
    try:
        if child.wait():raise RuntimeError('本机分析环境准备失败，请查看分析日志后重试')
    finally:
        if child.poll() is None:
            os.killpg(child.pid,signal.SIGTERM)
            try:child.wait(timeout=5)
            except subprocess.TimeoutExpired:os.killpg(child.pid,signal.SIGKILL);child.wait()


def prepare(root,uv):
    root.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ,SAM2_BUILD_CUDA='0',PYTORCH_ENABLE_MPS_FALLBACK='1',PYTHONDONTWRITEBYTECODE='1')
    requirements=Path(__file__).with_name('requirements-metal.txt')
    version=digest(requirements)+SAM_COMMIT
    python=root/'runtime/bin/python';stamp=root/'runtime/ready'
    with (root/'setup.lock').open('w') as lock:
        emit('正在准备本机 Metal 分析环境…')
        fcntl.flock(lock,fcntl.LOCK_EX)
        if not python.exists():run_child([uv,'venv','--python',sys.executable,str(root/'runtime')],env)
        if not stamp.exists() or stamp.read_text()!=version:
            emit('首次使用：正在安装本机分析组件（之后无需重复安装）…')
            run_child([uv,'pip','install','--python',str(python),'-r',str(requirements)],env)
            run_child([uv,'pip','install','--python',str(python),'--no-deps','--no-build-isolation',
                f'https://github.com/facebookresearch/sam2/archive/{SAM_COMMIT}.zip'],env)
            stamp.write_text(version)
        checkpoint=root/'sam2.1_hiera_small.pt'
        if not checkpoint.exists() or digest(checkpoint)!=MODEL_SHA:
            emit('首次使用：正在下载分割模型（约 176 MB，素材不会上传）…')
            partial=checkpoint.with_suffix('.part')
            try:
                # macOS curl uses the system trust store, including managed proxy
                # roots; a fresh Python distribution may have no CA bundle yet.
                run_child(['/usr/bin/curl','--fail','--location','--silent','--show-error',
                    '--retry','3','--connect-timeout','30','--max-time','900',
                    '--output',str(partial),MODEL_URL],env)
                if digest(partial)!=MODEL_SHA:raise RuntimeError('模型校验失败，请重试下载')
                partial.replace(checkpoint)
            finally:partial.unlink(missing_ok=True)
    return python,checkpoint,env


def main():
    p=argparse.ArgumentParser();p.add_argument('--request',required=True);p.add_argument('--output',required=True)
    p.add_argument('--root',required=True);p.add_argument('--uv',required=True);a=p.parse_args()
    def cancel(signum,frame):raise InterruptedError('本机分析已取消')
    signal.signal(signal.SIGTERM,cancel);signal.signal(signal.SIGINT,cancel)
    request=json.loads(Path(a.request).read_text())
    if digest(request['source_path'])!=request['asset_sha256']:raise ValueError('素材已更改，请重新载入')
    output=Path(a.output);output.parent.mkdir(parents=True,exist_ok=True)
    # Multiple windows may ask for the same source. Keep the lock across exec
    # so a cancelled/retried job cannot concurrently rewrite the mask cache.
    job_lock=output.with_suffix('.lock').open('w')
    fcntl.flock(job_lock,fcntl.LOCK_EX);os.set_inheritable(job_lock.fileno(),True)
    python,checkpoint,env=prepare(Path(a.root),a.uv)
    camera=output.with_suffix('.camera.json');camera.write_text(json.dumps(request['camera']))
    cache_key=hashlib.sha256(json.dumps(request,sort_keys=True).encode()).hexdigest()[:24]
    emit('正在本机分析画面；完成后会自动应用刚才的笔画…')
    args=[str(python),'-u',str(Path(__file__).with_name('analyze.py')),'--device','mps',
        '--ply',request['source_path'],'--output',str(output),'--camera',str(camera),
        '--sam-kind','sam2','--sam-checkpoint',str(checkpoint),'--width','384','--views','3',
        '--steps','450' if request['dynamic'] else '350','--frames','12','--points-per-side','16',
        '--method','split4d' if request['dynamic'] else 'saga','--end',str(request['duration']),
        '--prompt-time',str(request['time']),'--prompt-points',json.dumps(request.get('points',[])),
        '--mask-cache',str(output.parent/('masks-'+cache_key))]
    # Replace the controller, so desktop cancellation terminates the actual GPU job.
    os.execve(str(python),args,env)

if __name__=='__main__':
    try:main()
    except Exception as e:emit(str(e));sys.exit(1)
