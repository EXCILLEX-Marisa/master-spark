function verify_positions(root)
% Offline reference for the existing squared weights and signed mode shapes.
capture = jsondecode(fileread(fullfile(root, "renders.json")));
plan = capture.plan;
rows = {};
for r = reshape(capture.rates, 1, [])
    fs = r.rate;
    n = round(fs * plan.duration_s);
    kEvent = round(fs * plan.event_s);
    x = zeros(n, 1);
    x(1) = plan.impulse;
    basis = zeros(n, numel(r.coefficients));
    for m = 1:numel(r.coefficients)
        c = r.coefficients(m);
        basis(:, m) = filter([c.b0, c.b1, c.b2], [1, c.a1, c.a2], x);
    end
    for j = 1:numel(plan.cases)
        if iscell(plan.cases)
            s = plan.cases{j};
        else
            s = plan.cases(j);
        end
        yLegacy = zeros(n, 1);
        ySigned = zeros(n, 1);
        for m = 1:size(basis, 2)
            legacyTarget = sin(pi * m * (0.998 * s.pickup + 0.001))^2;
            signedTarget = sin(pi * m * s.pickup);
            pole = 1 - r.pickup_smooth_coeff;
            render = r.renders(strcmp({r.renders.id}, s.id));
            initial = render.start_pickup_gains(m);
            legacyGain = legacyTarget + (initial - legacyTarget) * pole.^(1:n)';
            signedGain = repmat(signedTarget, n, 1);
            if isfield(s, "pickup_after")
                atEvent = legacyGain(kEvent);
                target = sin(pi * m * (0.998 * s.pickup_after + 0.001))^2;
                expTail = pole.^(1:n-kEvent)';
                legacyGain(kEvent+1:end) = target + (atEvent - target) * expTail;
                target = sin(pi * m * s.pickup_after);
                signedGain(kEvent+1:end) = target + (signedTarget - target) * expTail;
            end
            force = sin(pi * m * s.excitation);
            yLegacy = yLegacy + basis(:, m) .* legacyGain * force^2;
            ySigned = ySigned + basis(:, m) .* signedGain * force;
        end
        for kind = ["legacy", "signed"]
            file = fullfile(root, string(fs), string(s.id) + "-" + kind + ".wav");
            [actual, waveRate] = audioread(file);
            assert(waveRate == fs && numel(actual) == n);
            expected = ySigned * r.output_gain;
            if kind == "legacy"
                expected = yLegacy * r.output_gain;
            end
            relativeRms = norm(actual - expected) / norm(expected);
            rows(end+1,:) = {fs, string(s.id), kind, relativeRms}; %#ok<AGROW>
        end
    end
end
writetable(cell2table(rows, 'VariableNames', ["rate", "id", "kind", "relative_rms"]), ...
    fullfile(root, "matlab-positions.csv"));
writelines(version, fullfile(root, "matlab-version.txt"));
end
