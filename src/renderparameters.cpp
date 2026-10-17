#include "renderparameters.h"
#include <cstring>
#include <stdexcept>

namespace sl {
ColorTransforms packColorTransforms(const Document &document) {
    if(document.nodes.empty() || document.nodes.size()>MaxNodes)
        throw std::invalid_argument("CST rendering requires 1–16 serial nodes.");
    ColorTransforms result{};
    for(size_t i=0;i<document.nodes.size();++i) {
        const auto &node=document.nodes[i];
        if(!node.cst)continue;
        const auto &effect=*node.cst;
        // Validate even disabled slots; avoid JSON allocations in the render loop.
        if(!validColorSpaceTransform(effect))
            throw std::invalid_argument("Invalid CST gamut or transfer function.");
        const auto matrix=colorTransformMatrix(effect);auto &gpu=result.nodes[i];
        gpu.state[3]=effect.inputGamut==effect.outputGamut && effect.inputTransfer==effect.outputTransfer;
        gpu.state[0]=effect.enabled;gpu.state[1]=int(effect.inputTransfer);gpu.state[2]=int(effect.outputTransfer);
        for(int row=0;row<3;++row)for(int column=0;column<3;++column)gpu.matrix[column*4+row]=matrix(row,column);
        gpu.matrix[15]=1;
    }
    return result;
}

RenderParameters packRenderParameters(const Document &document, const QMatrix4x4 &view,
    const QMatrix4x4 &projection, const QMatrix4x4 &correction, QSize pixelSize, float maxSigma) {
    if(document.nodes.empty() || document.nodes.size() > MaxNodes)
        throw std::invalid_argument("Rendering requires 1–16 serial nodes.");
    if(document.selected < 0 || size_t(document.selected) >= document.nodes.size())
        throw std::invalid_argument("Rendering requires a valid selected node.");
    for(const auto &node : document.nodes) {
        if(node.extraWindows.size() >= MaxWindows)
            throw std::invalid_argument("Rendering supports at most 8 Windows per node.");
        if(node.selectedWindow < 0 || size_t(node.selectedWindow) > node.extraWindows.size())
            throw std::invalid_argument("Rendering requires a valid selected Window.");
    }
    RenderParameters u{};
    std::memcpy(u.view, view.constData(), 64);
    std::memcpy(u.proj, projection.constData(), 64);
    std::memcpy(u.correction, correction.constData(), 64);
    u.frame[0]=document.time;u.frame[1]=pixelSize.width();u.frame[2]=pixelSize.height();u.frame[3]=maxSigma;
    u.options[0]=document.nodes.size();u.options[1]=document.selected;u.options[2]=document.bypass;u.options[3]=document.mask;
    auto put=[](float *out,QVector3D v){out[0]=v.x();out[1]=v.y();out[2]=v.z();};
    for(size_t i=0;i<document.nodes.size();++i) {
        const auto &n=document.nodes[i];auto &g=u.nodes[i];
        put(g.lift,n.lift.value());put(g.gamma,n.gamma.value());put(g.gain,n.gain.value());put(g.offset,n.offset.value());
        g.basic[0]=n.exposure;g.basic[1]=n.contrast;g.basic[2]=n.pivot;g.basic[3]=n.saturation;
        g.lift[3]=n.lift.master;g.gamma[3]=n.gamma.master;g.gain[3]=n.gain.master;g.offset[3]=n.offset.master;
        g.balanceTone[0]=n.temperature;g.balanceTone[1]=n.tint;g.balanceTone[2]=n.shadows;g.balanceTone[3]=n.highlights;
        g.chroma[0]=n.colorBoost;g.chroma[1]=n.hue;g.chroma[2]=n.lumMix;
        g.state[0]=n.enabled;g.state[1]=n.mix;g.state[2]=n.windowCount();g.state[3]=n.selectedWindow;
        for(int j=0;j<n.windowCount();++j) {
            const auto window=n.windowAt(document.time,j);auto &gpu=g.windows[j];
            gpu.state[0]=window.enabled;gpu.state[1]=window.inverted;gpu.state[2]=window.feather;gpu.state[3]=window.featherOut;
            gpu.info[0]=float(window.shape);
            const auto inv=window.worldToLocal();std::memcpy(gpu.inverse,inv.constData(),64);
        }
    }
    return u;
}
}
