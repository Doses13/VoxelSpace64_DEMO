// Bake original UV cutouts from photographic source pixels into 32px tiles.
// node tools/bake_flora.cjs <directory of source JPEGs> (requires jpeg-js)
const fs = require("node:fs"), path = require("node:path"), jpg = require("jpeg-js");
const source = process.argv[2];
const photos = new Map();
function sample(name, x, y) {
    if (!photos.has(name))
        photos.set(name, jpg.decode(fs.readFileSync(path.join(source,name+".jpg"))));
    const {data,width,height}=photos.get(name);
    const offset=4*(Math.min(height-1,Math.max(0,Math.floor(y)))*width+
                    Math.min(width-1,Math.max(0,Math.floor(x))));
    return data.subarray(offset,offset+3);
}
function scan(name,x0,y0,w,h,mask=name) {
    return (s,t)=>{
        const x=x0+s*w, y=y0+(1-t)*h;
        return sample(mask+"_alpha_1k",x,y)[0]>127 ? sample(name+"_diff_1k",x,y) : null;
    };
}
// A small branch card for the outer canopy. Overlap scanned individual
// leaves in staggered ranks without introducing painted color.
function branch(s,t) {
    for(let i=0;i<46;i++){
        const phi=i*2.39996, r=.398*Math.sqrt(i/46);
        const x=s-.5-r*Math.sin(phi), y=t-.5-r*Math.cos(phi);
        const u=.5+(x*Math.cos(phi)-y*Math.sin(phi))/.172;
        const v=.5+(x*Math.sin(phi)+y*Math.cos(phi))/.266;
        if(u>=0 && u<=1 && v>=0 && v<=1){
            const c=tiles[2](u,v);
            if(c)return c;
        }
    }
    return null;
}
// Local UVs use t=0 at a stem and t=1 at the tip.
const tiles=[
    (s,t)=>sample("palm_tree_bark_diff_1k",s*1024,2048*(1-t)),
    (s,t)=>{
        // Trace the central rib, then taper the photographed ribs to a split silhouette.
        const u=s*2-1, a=Math.abs(u);
        // Cut the edges inward on selected texel rows. A checker of fine
        // lines here would break into pinholes when sampled pointwise.
        const row=Math.floor(t*32);
        const notch=(row+(u<0?1:0))%3===0 ? .53 : 1;
        const width=Math.pow(Math.sin(Math.PI*t),.57)*(1.18-.45*t);
        if(a>.055 && a>width*notch)return null;
        const x=534+346*t-298*t*t;
        return sample("1582755",x+u*515,875-t*828);
    },
    scan("island_tree_01_leaves",161,9,192,399),
    (s,t)=>{
        const c=sample("833856",246+686*s,56+699*t);
        return c[0]>78 && c[0]>c[1]*1.19 && c[0]>c[2]*1.28 ? c : null;
    },
    (s,t)=>sample("calathea_orbifolia_01_diff_1k",925+24*s,46+t*478),
    (s,t)=>sample("590152",547+44*s,108+62*t),
    scan("fern_02",81,100,164,880),
    (s,t)=>sample("grass_medium_01_diff_1k",827+4*s,510-t*186),
    (s,t)=>sample("grass_medium_01_dry_diff_1k",827+4*s,510-t*186),
    scan("calathea_orbifolia_01",34,6,416,461),
    (s,t)=>sample("island_tree_01_branches_diff_1k",s*1024,t*1024),
    branch,
    (s,t)=>sample("rock_boulder_dry_diff_1k",s*1024,t*1024),
    (s,t)=>sample("bananas_diff_1k",349+198*s,314+t*173),
    scan("pachira_aquatica_01_leaves",31,38,451,417),
    scan("flower_heliophila",32,803,55,80),
    scan("flower_gazania",13,671,335,335),
    scan("fern_02",498,14,183,499),
    // Split a broad photographed leaf into a wind-torn banana blade.
    (s,t)=>{
        const row=Math.floor(t*32);
        if(row%6===3 && (s<.25 || s>.81))return null;
        return scan("calathea_orbifolia_01",34,6,416,461)(s,t);
    },
    (s,t)=>sample("1039610",724+s*405,528-t*345),
    (s,t)=>sample("975719",571+s*141,299-t*176)
];
const side=32, pixels=Buffer.alloc(side*side*4*tiles.length);
for(let y=0;y<side;y++) for(let x=0;x<side;x++) tiles.forEach((uv,i)=>{
    // Average only covered subpixels, with binary coverage at runtime.
    const sum=[0,0,0]; let n=0;
    for(let j=0;j<4;j++) for(let k=0;k<4;k++) {
        const c=uv((x+(j+.5)/4)/side,(y+(k+.5)/4)/side);
        if(!c)continue;
        for(let ch=0;ch<3;ch++)sum[ch]+=c[ch];
        n++;
    }
    if(n<(i===6||i===7||i===8||i===17 ? 3 : 7))return;
    const start=(y*side*tiles.length+i*side+x)*4;
    for(let ch=0;ch<3;ch++)pixels[start+ch]=Math.round(sum[ch]/n);
    pixels[start+3]=255;
});
fs.writeFileSync(path.join(__dirname,"../sandbox/assets/flora/foliage.rgba"),pixels);
