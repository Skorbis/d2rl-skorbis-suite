"""Skorbis UI Bundle - window art for "Windows and grids" (Character, Mercenary, Advanced Stats, Inventory, Stash, Cube).

    python copy_window_art.py <art folder> <out folder>

<art folder> = the Skorbis window art masters (sprites built from the game's own art, kept outside git);
<out folder> = the data mod's hd/global/ui/panel/skorbis (mod.js copies the sprites into the output mod).
Every sprite (+ its .lowend) is checked against its sha256 below, so a build always ships the tested art.
"""
import hashlib, os, shutil, sys

ART = {
    'character_bg.sprite': 'aa61132d41e892e8f97ea452c8328068e04f710ecb7a31e1613e0d4657f25066',
    'character_bg.lowend.sprite': 'aaf0169ed5725292fc61f7330519ed1cc3fa92da8da859f1c632729d541a407b',
    'merc_panel_ui.sprite': 'e35bd71e8e95c4f7db3d639aaadd0ba147cb95e838634c50ba0766cf05868569',
    'merc_panel_ui.lowend.sprite': 'ca7f232efe03d68183b77da7a540eb95409b33c65e00af88e868a1cfb37e4b4d',
    'stash_sidebartop.sprite': 'b53153a460fcff66f8fa81ec1579832f877c997abc6899104c808054f31497b7',
    'stash_sidebartop.lowend.sprite': '5dde76a1f6cae42b1ea6913015e57278a6d95ebcb5b04c1e1e71e1eb31c39da3',
    'inventory_background.sprite': '736e8f6f8798904736a423aed1fb604db3320007f468ea9fd355f368a2b8fb97',
    'inventory_background.lowend.sprite': '9e8b73fa6ce89dde80233099bd41e3f9fbf2c9b9952dd39d0bbe7391018ab4ed',
    'inventory_classic_background.sprite': '22275691355cd194e31c373d8d8b7d6244b172213585388bfea26f6939c8d8e6',
    'inventory_classic_background.lowend.sprite': '260b6f7c4199dd130584e75c6e3abc0b180d381da55b63b6f250caaf53bf6821',
    'inventory_sidebartop.sprite': 'b008d5adc0bf38469364aae109c277651bfe8a1540043b3a5a33facf99af6a91',
    'inventory_sidebartop.lowend.sprite': '70b01a162a77b4243086e6c24b4f20e5722b5f35623811e570985298b0c6fc45',
    'cube_panel.sprite': '54b380ca2fca378a42c09724c34819fc76532d00713d51ed85253a584a754018',
    'cube_panel.lowend.sprite': '638e5a63ae378fd3fe75d4118ccfefa0d810bfb47a4bc82793815481214b357e',
    'stash_personal.sprite': '7c3d78bd06adde9cfbc5debfda26f3793f70aaecfdabc309744d397fbe78f1cf',
    'stash_personal.lowend.sprite': 'bd0c7e96f070fe9706633c61e88407cf101fa7609adbb52cbc60e7594a621d8a',
    'stash_shared.sprite': 'ef65804cad15d49737f57f49ce432baa352c5bed9ae71cc8238c3ae47fc2f5eb',
    'stash_shared.lowend.sprite': 'a1aa8f2dfc594630a7b83e559959e5f4dd4c43e9bab6337bd4928cda03cc0d23',
    'stash_socketables.sprite': '17f271d90b9bb7c6ddc59f2b4a78907ff1c324afa4d79c80cb39d5929288a0bf',
    'stash_socketables.lowend.sprite': '1238571b2ab4db4cfe09e220c08a218ef2904d5b8a762f6786bdb42e92c64fd4',
    'stash_materials.sprite': '018a6e0d3758d9818dfa57092ea40cd0df728cca92e7e017fafcf9bdbf9ec336',
    'stash_materials.lowend.sprite': '1bcfe3233f527610b627b02e434e9e988480ff8552c1caf309211d62e85d6f37',
    'stash_tabs4.sprite': '21a5c395f5f9bf6505c6d81b5e111468da8085bab9f2d432395fcec300ffe11d',
    'stash_tabs4.lowend.sprite': '5dd558b711f40fdfe357b1fe65177d882cfc64313069baa6c69aff9947d05e49',
    'stash_tabnotification.sprite': '968b53e3e1e7d3c135777b0738386d7fae15119b2e896eae2be9845c296f3849',
    'stash_tabnotification.lowend.sprite': '19ef8dd9a60dea2d938514d268b77d45a4bac27568c3f89f1d77dd3d874e0b50',
    'stash_cubecover.sprite': 'd15e046e28ae6e39fcbc872bdccc4bc756538ec6613ced15de16c882d7ca6416',
    'stash_cubecover.lowend.sprite': '471aa4f43598d0bb417ad5880db4da3962bdeae8559c38f862914e49e03b18e1',
    'advancedstats_bg.sprite': 'd53c54f0bc45d104e6a0ef218ad061f2d236ce5ff6f6157cdf2e22aecbec86bd',
    'advancedstats_bg.lowend.sprite': 'e7efbf19ffec6eb38ac06c3233bcdedc2d447e31bf719861418bed485516dce0',
    'advancedstats_scrollbar.sprite': '977ce6fdc4e9d66aee8ecf77b174bb0c3a1c89e185c8e3e0522667e60f364100',
    'advancedstats_scrollbar.lowend.sprite': '5e37ced6b68d70fa0aeb3b1c2b7a54982a9041d6e4bf6c353c2645de979a21ec',
}


def sha256(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    bad = 0
    for name, want in ART.items():
        p = os.path.join(src, name)
        if not os.path.isfile(p):
            print('MISSING', name); bad += 1; continue
        if sha256(p) != want:
            print('WRONG HASH', name); bad += 1; continue
        shutil.copyfile(p, os.path.join(out, name))
    print('%d sprites copied, %d problems' % (len(ART) - bad, bad))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
