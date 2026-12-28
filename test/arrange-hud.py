"""Compare actual native SDL renders (requires Pillow)."""
import os, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image, ImageChops
with tempfile.TemporaryDirectory(dir='build') as tmp:
    base = Path(tmp).resolve()
    def render(seq):
        subprocess.run([sys.argv[1]], env=dict(os.environ, D4A_DATA=str(base), D4A_DEMO='0', D4A_TEST='1', D4A_RES='720x720', D4A_SECONDS='4', D4A_SCRIPT=('0:new,'+seq+',3:shot=@/image.png').replace('@',str(base))), check=True,stderr=subprocess.PIPE)
        return Image.open(base/'image.png').convert('RGB')
    normal = render('0:save=@/song,0:tap=A,0:tap=A,0.2:tap=RIGHT')
    baseline = render('0:tap=A')
    fx = render('0:tap=A,2:down=L2')
    assert ImageChops.difference(baseline,fx).crop((180,520,540,640)).getbbox(), 'FX layer missing'
    assert baseline.tobytes() == render('0:tap=A,1:down=L2,2:up=L2').tobytes(), 'FX changed layout or clipboard'
    held = render('0:tap=A,2:down=R2')
    assert ImageChops.difference(baseline,held).crop((160,500,550,635)).getbbox(), 'no grid layer'
    assert render('0:tap=A,1:down=R2,2:up=R2').tobytes() == baseline.tobytes(), 'grid stayed open'
    ghost = render('0:tap=A,0:tap=A,0.1:tap=L2,0.2:tap=RIGHT')
    def meter(bars):
        (base/'long').write_text((base/'song').read_text().replace('loop 0 1536 0',f'loop 9216 {384*bars} 1'))
        return render('0:load=@/long,0.1:down=SELECT')
    change = ImageChops.difference(meter(1),meter(4))
    assert any(sum(bool(change.getpixel((x,y))[0]) for x in range(365,710)) > 32 for y in range(500,680)), 'loop meter stuck after bar 16'
    assert ImageChops.difference(normal,ghost).crop((180,110,700,190)).getbbox(), 'no paste preview'
    stopped = render('0:locate=25,0.2:play')
    follow = render('0:down=A,0.1:down=SELECT,0.2:tap=Y,0.3:up=SELECT,0.4:up=A,0.5:locate=25,0.7:play')
    assert ImageChops.difference(stopped,follow).crop((200,85,700,115)).getbbox(), 'follow ruler unchanged'
    undo = '0:tap=A,0.1:tap=A,0.2:tap=L2,0.3:tap=RIGHT,0.4:tap=R2,2.5:down=SELECT,2.6:tap=Y'
    assert render(undo).tobytes() == render(undo+',2.7:toast=Undo: Paste clip').tobytes(), 'missing contextual undo'
    print('ARRANGE native HUD: loop, paste and follow OK')
