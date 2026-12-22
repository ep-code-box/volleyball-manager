# 화자 비교 도구: 가중치(옛 피클)는 텐서 자료형만 허용해서 읽는다
import pickle, types, collections, torch, numpy as np, librosa
OK={('collections','OrderedDict'),('torch._utils','_rebuild_tensor_v2'),('torch._utils','_rebuild_tensor'),('torch','FloatStorage'),('torch','LongStorage'),('torch','DoubleStorage'),('torch','IntStorage'),('torch','Size')}
class U(pickle.Unpickler):
    def find_class(self,m,n):
        if (m,n) not in OK: raise pickle.UnpicklingError(f'허용 안 함 {m}.{n}')
        return super().find_class(m,n)
pm=types.ModuleType('pm'); pm.Unpickler=U; pm.load=lambda f,**k:U(f,**k).load(); pm.UnpicklingError=pickle.UnpicklingError
_l=torch.load; torch.load=lambda f,**k:_l(f,map_location='cpu',pickle_module=pm,weights_only=False)
from resemblyzer import VoiceEncoder
ve=VoiceEncoder('cpu',verbose=False); torch.load=_l
def emb(x,fs=24000): return ve.embed_utterance(librosa.resample(np.tile(x,max(1,int(2*fs/len(x))+1)).astype(np.float32),orig_sr=fs,target_sr=16000))
