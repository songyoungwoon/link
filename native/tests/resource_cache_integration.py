# Copyright 2026 Song Youngwoon
# SPDX-License-Identifier: Apache-2.0
"""Disposable native resource-cache-v1 interoperability and rejection checks."""
from __future__ import annotations
import argparse
import importlib.util
import json
from pathlib import Path
import queue
import socket
import subprocess
import tempfile
import threading
import time

class Probe:
    def __init__(self, executable):
        self.process=subprocess.Popen([str(executable)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8',bufsize=1)
        self.responses=queue.Queue()
        def read():
            for line in self.process.stdout:
                try:self.responses.put(json.loads(line))
                except ValueError:self.responses.put({'okay':False,'error':'Invalid probe output: '+line})
        threading.Thread(target=read,daemon=True).start()
    def ask(self, command, *, okay=True):
        self.process.stdin.write(command+'\n');self.process.stdin.flush()
        response=self.responses.get(timeout=25)
        assert response['okay']==okay,(command,response)
        return response
    def close(self):
        self.process.stdin.close()
        try:code=self.process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            self.process.terminate();code=self.process.wait(timeout=4)
            raise RuntimeError('Disposable native cache probe did not close')
        assert code==0,self.process.stderr.read()
        self.process.stdout.close();self.process.stderr.close()

class Fixture:
    def __init__(self, link, folder, *, legacy=False, mode='normal'):
        self.link=link;self.root=Path(folder);self.world=self.root/'sample';self.world.mkdir(parents=True)
        for slug in ['sample','second']:
            world=self.root/slug;world.mkdir(exist_ok=True)
            (world/'world.link').write_bytes(b'world {}\n')
            (world/'scene.element').write_bytes(b'A'*384)
        self.kinds=[];self.mode=mode;self.connections=0
        owner=self
        class Handler(link.LinkTCPHandler):
            def _header(self,deadline):
                kind,identifier,size=super()._header(deadline);owner.kinds.append(kind)
                if legacy and kind==link.MESSAGE_GET_CACHED:
                    raise link.ProtocolError(link.ERROR_BAD_REQUEST,'Expected GET with a byte limit and resource path.',identifier)
                return kind,identifier,size
            def handle(self):
                owner.connections+=1
                if owner.mode=='normal':return super().handle()
                try:
                    deadline=time.monotonic()+3
                    kind,identifier,size=self._header(deadline)
                    hello=link.receive_exact(self.request,size,deadline)
                    link.send_frame(self.request,link.MESSAGE_WELCOME,0,hello)
                    kind,identifier,size=self._header(deadline)
                    request=link.receive_exact(self.request,size,deadline)
                    cap=int.from_bytes(request[:4],'big')
                    body=b'\x00'+b'0'*64+b'A'
                    if owner.mode=='unmatched':body=b'\x01'+b'0'*64
                    elif owner.mode=='bad-token':body=b'\x00'+b'Z'*64+b'A'
                    elif owner.mode=='bad-status':body=b'\x02'+b'0'*64
                    elif owner.mode=='oversize':
                        self.request.sendall(link.HEADER.pack(b'LINK',0,1,8,0,identifier,cap+66));return
                    elif owner.mode=='truncated':
                        self.request.sendall(link.HEADER.pack(b'LINK',0,1,8,0,identifier,65)+b'\x00'+b'0'*8);return
                    elif owner.mode=='forbidden':link.send_error(self.request,link.ERROR_FORBIDDEN,'Denied',identifier);return
                    elif owner.mode=='other-bad-request':link.send_error(self.request,link.ERROR_BAD_REQUEST,'Invalid path',identifier);return
                    if owner.mode=='bad-id':identifier+=1
                    link.send_frame(self.request,8,identifier,body)
                except (OSError,EOFError):pass
        self.server=link.create_server('127.0.0.1',0,self.root)
        self.server.RequestHandlerClass=Handler
        self.thread=threading.Thread(target=self.server.serve_forever,kwargs={'poll_interval':.01},daemon=True);self.thread.start()
        self.address='link://127.0.0.1:'+str(self.server.server_address[1])+'/sample'
    def close(self):self.server.shutdown();self.server.server_close();self.thread.join(timeout=3)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe',type=Path,required=True)
    parser.add_argument('--server',type=Path,required=True)
    args=parser.parse_args()
    specification=importlib.util.spec_from_file_location('cache_test_server',args.server.resolve())
    link=importlib.util.module_from_spec(specification);specification.loader.exec_module(link)
    evidence=[]
    with tempfile.TemporaryDirectory(prefix='link-resource-cache-') as directory:
        folder=Path(directory);fixtures=[];probe=Probe(args.probe.resolve())
        def fixture(name,**options):
            value=Fixture(link,folder/name,**options);fixtures.append(value);return value
        def fetch(host,path='scene.element',cap=1024,**options):return probe.ask('FETCH '+host+' '+json.dumps(path,ensure_ascii=False)+' '+str(cap),**options)
        try:
            main_server=fixture('main')
            a=main_server.address
            first=fetch(a);second=fetch(a)
            assert first['size']==384 and second['hits']==1 and second['networkBodyBytes']==384 and second['avoidedBodyBytes']==384
            # A content validator must detect same-length edits even when mtime
            # is restored; it is not a timestamp-only freshness guess.
            import os
            resource=main_server.world/'scene.element';before=resource.stat()
            resource.write_bytes(b'B'*384);os.utime(resource,ns=(before.st_atime_ns,before.st_mtime_ns))
            changed=fetch(a)
            assert changed['prefix']==(b'B'*32).hex() and changed['networkBodyBytes']==768 and changed['hits']==1
            third=fetch(a)
            assert third['hits']==2 and third['avoidedBodyBytes']==768
            evidence.append({'case':'revalidation-and-same-size-edit','networkBodyBytes':third['networkBodyBytes'],'avoidedBodyBytes':third['avoidedBodyBytes']})
            # Identical bytes at another world/authority/cap must be a cold
            # request, not a validator leaked across that cache namespace.
            hits=third['hits'];misses=third['misses']
            (main_server.root/'second/scene.element').write_bytes(b'B'*384)
            world=fetch(a.rsplit('/',1)[0]+'/second')
            assert world['hits']==hits and world['misses']==misses+1
            remote=fixture('other');(remote.world/'scene.element').write_bytes(b'B'*384)
            origin=fetch(remote.address);limit=fetch(a,cap=512)
            assert origin['hits']==hits and limit['hits']==hits and limit['misses']==misses+3
            evidence.append({'case':'authority-world-cap-isolation','passed':True})
            resource.unlink();fetch(a,okay=False)
            resource.write_bytes(b'C'*384)
            restored=fetch(a);assert restored['prefix']==(b'C'*32).hex()
            fetch(a,'later.element',okay=False)
            (main_server.world/'later.element').write_bytes(b'created')
            assert fetch(a,'later.element')['size']==7
            evidence.append({'case':'deleted-and-previously-missing-resources','passed':True})
            before_connections=main_server.connections
            probe.ask('CANCEL '+a+' "scene.element" 1024',okay=False)
            time.sleep(.03);assert main_server.connections==before_connections
            evidence.append({'case':'pre-cancelled-cache-hit-does-not-connect','passed':True})
            probe.ask('CONFIG 1 2048')
            for name in ['one','two','three']:
                (main_server.world/(name+'.element')).write_bytes(name.encode()*200)
                check=fetch(a,name+'.element',1024)
                assert check['bytes']<=2048 and check['peakOwnedBytes']<=2048
            cold=fetch(a,'one.element',1024)
            assert cold['misses']==4 and cold['hits']==0
            evidence.append({'case':'lru-retained-and-pending-byte-budget','peakOwnedBytes':cold['peakOwnedBytes']})
            probe.ask('CONFIG 1 33554432')
            legacy=fixture('legacy',legacy=True)
            probe.ask('OPEN '+legacy.address)
            l1=probe.ask('GET "world.link" 1024');l2=probe.ask('GET "scene.element" 1024');probe.ask('CLOSE')
            assert l2['legacyFallbacks']==1 and legacy.kinds.count(7)==1 and legacy.kinds.count(3)==2
            evidence.append({'case':'legacy-server-fresh-connection-fallback','passed':True})
            probe.ask('CONFIG 0 33554432')
            assert fetch(a)['size']==384
            assert main_server.kinds[-2:]==[3,6] or main_server.kinds[-1]==3
            evidence.append({'case':'legacy-get-remains-available','passed':True})
            probe.ask('CONFIG 1 33554432')
            for mode in ['unmatched','bad-token','bad-status','oversize','truncated','forbidden','other-bad-request','bad-id']:
                malformed=fixture(mode,mode=mode)
                fetch(malformed.address,okay=False)
                assert malformed.connections==1
                assert probe.ask('STATS')['legacyFallbacks']==0
            evidence.append({'case':'malformed-and-denied-responses-never-downgrade','passed':True})
            probe.ask('CLEAR')
            (main_server.world/'large.glb').write_bytes(b'G'*(8*1024*1024))
            probe.ask('OPEN '+a)
            for _ in range(8):state=probe.ask('GET "large.glb" 16777216')
            assert state['hits']==7 and state['networkBodyBytes']==8*1024*1024 and state['avoidedBodyBytes']==56*1024*1024
            probe.ask('GET "large.glb" 16777216',okay=False);probe.ask('CLOSE')
            evidence.append({'case':'cache-hits-still-count-toward-64MiB-world-budget','avoidedBodyBytes':state['avoidedBodyBytes']})
            probe.ask('CLEAR');probe.ask('OPEN '+a)
            for _ in range(256):probe.ask('GET "world.link" 1024')
            probe.ask('GET "world.link" 1024',okay=False);probe.ask('CLOSE')
            evidence.append({'case':'cache-hits-retain-256-request-limit','passed':True})
        finally:
            probe.close()
            for value in reversed(fixtures):value.close()
    print(json.dumps({'passed':True,'cases':evidence},indent=2))

if __name__=='__main__':main()
