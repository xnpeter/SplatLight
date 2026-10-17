#pragma once
#include <QPointF>
#include <array>
// CIE 2019, CIE 1931 chromaticity coordinates of spectrum loci, 2-degree observer.
// Dataset: https://doi.org/10.25039/CIE.DS.mifmy4x4
// Source: https://files.cie.co.at/Publications-datasets/CIE_cc_1931_2deg.csv
// These numerical data are licensed CC BY-SA 4.0:
// https://creativecommons.org/licenses/by-sa/4.0/
// Modification: retain every fifth 1-nm sample (360..830 nm) for a reference polyline.
// Original CSV MD5: 3425c45ef187eaedcb14081e3f8b320a.
// This data license is separate from the application's implementation license.
namespace ScopeReference {
inline const std::array<QPointF,95> cie1931Locus={
    QPointF(0.17556,0.00529),QPointF(0.17516,0.00526),QPointF(0.17482,0.00522),QPointF(0.17451,0.00518),QPointF(0.17411,0.00496),
    QPointF(0.17401,0.00498),QPointF(0.17380,0.00492),QPointF(0.17356,0.00492),QPointF(0.17334,0.00480),QPointF(0.17302,0.00478),
    QPointF(0.17258,0.00480),QPointF(0.17209,0.00483),QPointF(0.17141,0.00510),QPointF(0.17030,0.00579),QPointF(0.16888,0.00690),
    QPointF(0.16690,0.00855),QPointF(0.16441,0.01086),QPointF(0.16111,0.01379),QPointF(0.15664,0.01771),QPointF(0.15099,0.02274),
    QPointF(0.14396,0.02970),QPointF(0.13550,0.03988),QPointF(0.12412,0.05780),QPointF(0.10960,0.08684),QPointF(0.09129,0.13270),
    QPointF(0.06871,0.20072),QPointF(0.04539,0.29498),QPointF(0.02346,0.41270),QPointF(0.00817,0.53842),QPointF(0.00386,0.65482),
    QPointF(0.01387,0.75019),QPointF(0.03885,0.81202),QPointF(0.07430,0.83380),QPointF(0.11416,0.82621),QPointF(0.15472,0.80586),
    QPointF(0.19288,0.78163),QPointF(0.22962,0.75433),QPointF(0.26578,0.72432),QPointF(0.30160,0.69231),QPointF(0.33736,0.65885),
    QPointF(0.37310,0.62445),QPointF(0.40873,0.58961),QPointF(0.44406,0.55472),QPointF(0.47878,0.52020),QPointF(0.51249,0.48659),
    QPointF(0.54479,0.45443),QPointF(0.57515,0.42423),QPointF(0.60293,0.39650),QPointF(0.62704,0.37249),QPointF(0.64823,0.35140),
    QPointF(0.66576,0.33401),QPointF(0.68008,0.31975),QPointF(0.69151,0.30834),QPointF(0.70061,0.29930),QPointF(0.70792,0.29203),
    QPointF(0.71403,0.28593),QPointF(0.71903,0.28094),QPointF(0.72303,0.27695),QPointF(0.72599,0.27401),QPointF(0.72827,0.27173),
    QPointF(0.72997,0.27003),QPointF(0.73109,0.26891),QPointF(0.73199,0.26801),QPointF(0.73272,0.26728),QPointF(0.73342,0.26658),
    QPointF(0.73405,0.26595),QPointF(0.73439,0.26561),QPointF(0.73459,0.26541),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),
    QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),
    QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),
    QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),
    QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),
    QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531),QPointF(0.73469,0.26531)
   };
}
