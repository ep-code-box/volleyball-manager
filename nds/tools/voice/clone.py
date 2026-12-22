import types, numpy as np, mlx.core as mx, librosa
from mlx_audio.tts.utils import load_model
FS=24000
def open_model():
    m=load_model('/Users/lastep/Code/tts_qwen/model'); orig=m._prepare_icl_generation_inputs; m._ins=''
    def prep(*a,**k):
        e,t,p,r=orig(*a,**k)
        if m._ins:
            ids=mx.array(m.tokenizer.encode(f"<|im_start|>user\n{m._ins}<|im_end|>\n"))[None,:]; e=mx.concatenate([m.talker.text_projection(m.talker.get_text_embeddings()(ids)).astype(e.dtype),e],axis=1)
        return e,t,p,r
    m._prepare_icl_generation_inputs=prep; return m
def design(m,text,ins,seed,n=400): mx.random.seed(seed); return np.concatenate([np.array(q.audio).reshape(-1) for q in m.generate(text,instruct=ins,lang_code='korean',max_tokens=n)])
def clone(m,text,ins,ref,ref_text,seed,n=120):      # ref 를 말한 사람이 이어서 text 를 말한다
    mx.random.seed(seed); m._ins=ins; return np.concatenate([np.array(q.audio).reshape(-1) for q in m._generate_icl(text=text,ref_audio=mx.array(ref),ref_text=ref_text,language='korean',max_tokens=n,repetition_penalty=1.1,temperature=.8)])
