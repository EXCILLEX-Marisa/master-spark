function energy_coupling_reference(manifestPath, outputPath)
% Continuous MATLAB solution of an energy-dependent coupling law.
m = jsondecode(fileread(manifestPath));
assert(m.schema == 1 && strcmp(m.model,'energy_coupling'));
assert(~isfolder(outputPath), 'Output directory must be new');
mkdir(outputPath);
t = (0:round(m.duration_s*m.sample_rate))' / m.sample_rate;
opts = odeset('RelTol',1e-11,'AbsTol',1e-13,'MaxStep',.0025);
for k = 1:numel(m.cases)
    c = m.cases(k);
    omega = 2*pi*(c.frequencies_hz(:)-m.carrier_hz);
    gamma = log(1000)./c.t60_s(:);
    rhs = @(time,z) derivative(z,omega,gamma,c);
    initial = complex(c.initial_amplitude(:));
    if c.kick_sample < 0
        [~,z] = ode113(rhs,t,initial,opts);
    else
        event = c.kick_sample+1;
        [~,before] = ode113(rhs,t(1:event),initial,opts);
        [~,after] = ode113(rhs,t(event:end),before(end,:).'+c.kick_amplitude(:),opts);
        z = [before(1:end-1,:);after];
    end
    writeTrace(fullfile(outputPath,[c.id '.f64']),z);
end
writelines(string(version), fullfile(outputPath,'version.txt'));
end

function dz = derivative(z,omega,gamma,c)
e = real(z'*z);
g = 2*pi*(c.g0_hz+c.delta_hz*e/(e+c.es));
dz = (-diag(gamma)-1i*[omega(1),g;g,omega(2)])*z;
end

function writeTrace(path,state)
stream = fopen(path,'w','ieee-le');
assert(stream >= 0);
cleanup = onCleanup(@() fclose(stream));
a = [real(state(:,1)),imag(state(:,1)),real(state(:,2)),imag(state(:,2))];
assert(fwrite(stream,a.','double') == numel(a));
end
